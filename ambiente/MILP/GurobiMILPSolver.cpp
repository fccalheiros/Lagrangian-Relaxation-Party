#ifdef USE_GUROBI

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "GurobiMILPSolver.h"

#include <algorithm>

// The library is delay-loaded on Windows: calling it when it is missing would end the program.
static bool IsLibraryPresent() {
#ifdef _WIN32
    std::string name = "gurobi" + std::to_string(GRB_VERSION_MAJOR) + std::to_string(GRB_VERSION_MINOR) + ".dll";
    return LoadLibraryA(name.c_str()) != nullptr;
#else
    return true;
#endif
}

GurobiMILPSolver::~GurobiMILPSolver() {
    if (_env)
        GRBfreeenv(_env);
}

bool GurobiMILPSolver::Start() {
    if (_startAttempted)
        return _startError.empty();
    _startAttempted = true;

    if (!IsLibraryPresent()) {
        _startError = "Gurobi library not found";
        return false;
    }
    if (GRBemptyenv(&_env)
        || GRBsetintparam(_env, GRB_INT_PAR_OUTPUTFLAG, 0)
        || GRBsetintparam(_env, GRB_INT_PAR_THREADS, 1)
        || GRBsetdblparam(_env, GRB_DBL_PAR_MIPGAP, 0.0)
        || GRBstartenv(_env)) {
        _startError = "Gurobi did not start";
        if (_env)
            _startError += std::string(": ") + GRBgeterrormsg(_env);
        return false;
    }
    return true;
}

bool GurobiMILPSolver::IsAvailable(std::string& reason) {
    bool available = Start();
    reason = _startError;
    return available;
}

MILPResult GurobiMILPSolver::Solve(const MILPModel& model, const MILPOptions& options) {
    MILPResult result;
    if (!Start()) {
        result.message = _startError;
        return result;
    }

    GRBmodel* gurobiModel = nullptr;
    bool solved = LoadModel(model, &gurobiModel)
        && SetOptions(gurobiModel, options)
        && GRBoptimize(gurobiModel) == 0
        && ReadResult(model, gurobiModel, result);
    if (!solved) {
        result = MILPResult();
        result.message = gurobiModel ? GRBgetmerrormsg(gurobiModel) : GRBgeterrormsg(_env);
    }
    if (gurobiModel)
        GRBfreemodel(gurobiModel);
    return result;
}

// The C API takes non-const pointers but only reads these arrays.
bool GurobiMILPSolver::LoadModel(const MILPModel& model, GRBmodel** gurobiModel) {
    std::vector<char> types(model.objective.size(), GRB_BINARY);
    if (GRBnewmodel(_env, gurobiModel, "residual", static_cast<int>(model.objective.size()),
            const_cast<double*>(model.objective.data()), nullptr, nullptr, types.data(), nullptr))
        return false;

    for (const MILPRow& row : model.rows) {
        char sense = GRB_EQUAL;
        if (row.sense == ConstraintSign::LowerEqual)
            sense = GRB_LESS_EQUAL;
        else if (row.sense == ConstraintSign::GreaterEqual)
            sense = GRB_GREATER_EQUAL;
        if (GRBaddconstr(*gurobiModel, static_cast<int>(row.columns.size()), const_cast<int*>(row.columns.data()),
                const_cast<double*>(row.coefficients.data()), sense, row.rhs, nullptr))
            return false;
    }
    return GRBsetdblattr(*gurobiModel, GRB_DBL_ATTR_OBJCON, model.objectiveOffset) == 0;
}

// Translates what is known about the problem; the tolerance absorbs the round-off of the objective.
bool GurobiMILPSolver::SetOptions(GRBmodel* gurobiModel, const MILPOptions& options) {
    const double tolerance = 1e-4;
    double gap = std::max(0.0, options.optimalityGap - tolerance);
    double cutoff = std::min(options.knownUpperBound - gap, GRB_INFINITY);
    double goodEnough = std::max(options.knownLowerBound + gap, -GRB_INFINITY);
    GRBenv* env = GRBgetenv(gurobiModel);
    return GRBsetdblparam(env, GRB_DBL_PAR_TIMELIMIT, options.timeLimitSeconds) == 0
        && GRBsetdblparam(env, GRB_DBL_PAR_CUTOFF, cutoff) == 0
        && GRBsetdblparam(env, GRB_DBL_PAR_BESTOBJSTOP, goodEnough) == 0
        && GRBsetdblparam(env, GRB_DBL_PAR_MIPGAPABS, gap) == 0;
}

bool GurobiMILPSolver::ReadResult(const MILPModel& model, GRBmodel* gurobiModel, MILPResult& result) {
    int status = 0;
    double nodes = 0.0;
    double simplexIterations = 0.0;
    if (GRBgetintattr(gurobiModel, GRB_INT_ATTR_STATUS, &status)
        || GRBgetintattr(gurobiModel, GRB_INT_ATTR_SOLCOUNT, &result.solutions)
        || GRBgetdblattr(gurobiModel, GRB_DBL_ATTR_NODECOUNT, &nodes)
        || GRBgetdblattr(gurobiModel, GRB_DBL_ATTR_ITERCOUNT, &simplexIterations)
        || GRBgetdblattr(gurobiModel, GRB_DBL_ATTR_RUNTIME, &result.seconds))
        return false;
    result.nodes = static_cast<long long>(nodes);
    result.simplexIterations = static_cast<long long>(simplexIterations);

    switch (status) {
    case GRB_OPTIMAL:
    case GRB_USER_OBJ_LIMIT:  // as good as the known lower bound allows
        result.status = MILPStatus::OPTIMAL;
        break;
    case GRB_INFEASIBLE:
    case GRB_INF_OR_UNBD:  // binary variables cannot be unbounded
        result.status = MILPStatus::INFEASIBLE;
        return true;
    case GRB_CUTOFF:
        result.status = MILPStatus::NO_IMPROVEMENT;
        return true;
    case GRB_TIME_LIMIT:
        result.status = result.solutions > 0 ? MILPStatus::TIME_LIMIT_FEASIBLE : MILPStatus::TIME_LIMIT_NO_SOLUTION;
        break;
    default:
        result.message = "Gurobi status " + std::to_string(status);
        return true;
    }

    // The bound attribute is missing when the time ends too early.
    result.hasBound = GRBgetdblattr(gurobiModel, GRB_DBL_ATTR_OBJBOUND, &result.bound) == 0
        && result.bound > -GRB_INFINITY;
    if (result.solutions == 0)
        return true;

    result.solution.resize(model.objective.size());
    return GRBgetdblattr(gurobiModel, GRB_DBL_ATTR_OBJVAL, &result.value) == 0
        && GRBgetdblattrarray(gurobiModel, GRB_DBL_ATTR_X, 0, static_cast<int>(result.solution.size()),
            result.solution.data()) == 0;
}

#endif

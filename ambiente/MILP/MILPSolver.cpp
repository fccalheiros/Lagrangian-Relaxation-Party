#include "MILPSolver.h"

#include <iostream>

#ifdef USE_GUROBI
#include "GurobiMILPSolver.h"
#endif

const char* MILPStatusName(MILPStatus status) {
    switch (status) {
    case MILPStatus::OPTIMAL: return "optimal";
    case MILPStatus::INFEASIBLE: return "infeasible";
    case MILPStatus::TIME_LIMIT_FEASIBLE: return "time_feasible";
    case MILPStatus::TIME_LIMIT_NO_SOLUTION: return "time_no_solution";
    case MILPStatus::FAILED: return "failed";
    }
    return "failed";
}

std::unique_ptr<MILPSolver> CreateMILPSolver(MILPSolverType type) {
#ifdef USE_GUROBI
    if (type == MILPSolverType::GUROBI)
        return std::make_unique<GurobiMILPSolver>();
#endif
    return nullptr;
}

MILPSolver* GetThreadMILPSolver(MILPSolverType type) {
    static thread_local std::unique_ptr<MILPSolver> solver = CreateMILPSolver(type);
    return solver.get();
}

void DisableUnavailableMILP(MILPConfig& config) {
    if (!config.enabled)
        return;
    std::string reason = "solver not compiled in";
    std::unique_ptr<MILPSolver> solver = CreateMILPSolver(config.solver);
    if (solver && solver->IsAvailable(reason))
        return;
    config.enabled = false;
    std::cout << "Warning: MILP disabled: " << reason << std::endl;
}

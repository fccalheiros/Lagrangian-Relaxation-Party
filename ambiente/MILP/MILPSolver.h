#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../Configuration.h"
#include "MILPModel.h"

enum class MILPStatus {
    OPTIMAL,
    INFEASIBLE,
    TIME_LIMIT_FEASIBLE,
    TIME_LIMIT_NO_SOLUTION,
    FAILED
};

struct MILPResult {
    MILPStatus status = MILPStatus::FAILED;
    double value = 0.0;            // includes the offset; valid only with a solution
    bool hasBound = false;
    double bound = 0.0;            // includes the offset; valid only when hasBound
    std::vector<double> solution;  // one value per column; empty without a solution
    double seconds = 0.0;
    long long nodes = 0;           // branch and bound nodes of the solver
    long long simplexIterations = 0;
    int solutions = 0;             // feasible solutions found
    std::string message;           // reason of a failure
};

const char* MILPStatusName(MILPStatus status);

class MILPSolver {
public:
    virtual ~MILPSolver() = default;
    // False when the solver cannot run on this machine; reason tells why.
    virtual bool IsAvailable(std::string& reason) = 0;
    virtual MILPResult Solve(const MILPModel& model, double timeLimitSeconds) = 0;
};

// Returns null when the solver was not compiled in.
std::unique_ptr<MILPSolver> CreateMILPSolver(MILPSolverType type);

// Solver of the calling thread, created on its first use: starting one checks the license.
MILPSolver* GetThreadMILPSolver(MILPSolverType type);

// Turns the MILP off, with a warning, when its solver cannot run.
void DisableUnavailableMILP(MILPConfig& config);

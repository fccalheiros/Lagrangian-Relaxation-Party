#pragma once

#include <string>

#include "gurobi_c.h"
#include "MILPSolver.h"

// Solves with the Gurobi C API, on the calling thread only.
// The environment is started once and reused; an instance must not be shared by threads.
class GurobiMILPSolver : public MILPSolver {
private:
    GRBenv* _env = nullptr;
    bool _startAttempted = false;
    std::string _startError;

    // Checks the library and the license; a failure is remembered and not tried again.
    bool Start();
    bool LoadModel(const MILPModel& model, GRBmodel** gurobiModel);
    bool SetOptions(GRBmodel* gurobiModel, const MILPOptions& options);
    bool ReadResult(const MILPModel& model, GRBmodel* gurobiModel, MILPResult& result);

public:
    GurobiMILPSolver() = default;
    ~GurobiMILPSolver() override;
    GurobiMILPSolver(const GurobiMILPSolver&) = delete;
    GurobiMILPSolver& operator=(const GurobiMILPSolver&) = delete;

    bool IsAvailable(std::string& reason) override;
    MILPResult Solve(const MILPModel& model, const MILPOptions& options) override;
};

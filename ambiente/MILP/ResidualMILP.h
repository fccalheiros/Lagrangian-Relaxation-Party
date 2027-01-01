#pragma once

#include <memory>

#include "../Configuration.h"
#include "../Manager.h"
#include "MILPSolver.h"

// Solves what is left of a node with a MILP solver and updates its bounds and incumbent.
// Each thread needs its own instance.
class ResidualMILP {
private:
    const MILPConfig& _config;
    std::unique_ptr<MILPSolver> _solver;

public:
    explicit ResidualMILP(const MILPConfig& config);

    // The problem left in the manager is within the size limits.
    bool Fits(Manager* manager) const;
    void Solve(Manager* manager, float initialCost);
};

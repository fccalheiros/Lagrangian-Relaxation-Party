#pragma once

#include <memory>

#include "../Configuration.h"
#include "../Manager.h"
#include "MILPSolver.h"

// Solves what is left of a node with a MILP solver.
// Each thread needs its own instance.
class ResidualMILP {
private:
    const MILPConfig& _config;
    double _optimalityGap;
    std::unique_ptr<MILPSolver> _solver;

public:
    // Bounds closer than optimalityGap prove a node.
    ResidualMILP(const MILPConfig& config, double optimalityGap);

    // Largest problem it takes.
    ProblemLimits Limits() const;
    // Updates the UB and the incumbent of the manager; returns the best lower bound proved for the node.
    float Solve(Manager* manager, float initialCost);
};

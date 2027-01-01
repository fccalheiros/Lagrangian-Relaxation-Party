#include "ResidualMILP.h"

#include "ResidualMILPBuilder.h"

#include <algorithm>

ResidualMILP::ResidualMILP(const MILPConfig& config, double optimalityGap)
    : _config(config), _optimalityGap(optimalityGap), _solver(CreateMILPSolver(config.solver)) {}

ProblemLimits ResidualMILP::Limits() const {
    ProblemLimits limits;
    limits.maxVariables = _config.maxVariables;
    limits.maxConstraints = _config.maxConstraints;
    return limits;
}

float ResidualMILP::Solve(Manager* manager, float initialCost) {
    ResidualMILPBuilder builder(manager);
    size_t constraintCount = manager->_constraints.size() + manager->_constraintsND.size();
    MILPModel model = builder.Build(initialCost, _config.includeCuts, _config.maxConstraints);

    MILPOptions options;
    options.timeLimitSeconds = _config.timeLimit;
    options.knownUpperBound = manager->getUpperBound();
    options.knownLowerBound = manager->getLowerBound();
    options.optimalityGap = _optimalityGap;
    MILPResult result = _solver->Solve(model, options);

    NodeTrace& trace = manager->GetTrace();
    trace.MILP(model.objective.size(), constraintCount, model.rows.size() - constraintCount, result);
    if (result.status == MILPStatus::FAILED) {
        trace.Message("MILP failed: " + result.message);
        return manager->getLowerBound();
    }

    if (result.solutions > 0 && result.value < manager->getUpperBound()) {
        std::vector<Variable*> solution;
        builder.ExtractSolution(result, solution);
        manager->UpdateBounds(manager->getLowerBound(), static_cast<float>(result.value), solution, true);
    }

    // Fixing keeps only what can improve the UB, so an infeasible residual proves the UB for this node.
    if (result.status == MILPStatus::INFEASIBLE || result.status == MILPStatus::NO_IMPROVEMENT)
        return manager->getUpperBound();
    if (!result.hasBound)
        return manager->getLowerBound();
    return std::max(manager->getLowerBound(), static_cast<float>(result.bound));
}

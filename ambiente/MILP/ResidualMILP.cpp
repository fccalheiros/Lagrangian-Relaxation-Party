#include "ResidualMILP.h"

#include "ResidualMILPBuilder.h"

ResidualMILP::ResidualMILP(const MILPConfig& config) : _config(config), _solver(CreateMILPSolver(config.solver)) {}

// Cuts are left out: they only take the room left by the other constraints.
static size_t CountConstraints(Manager* manager) {
    return manager->_constraints.size() + manager->_constraintsND.size();
}

bool ResidualMILP::Fits(Manager* manager) const {
    return manager->getActiveVariablesCount() + manager->getPricedOutVariablesCount() <= _config.maxVariables
        && CountConstraints(manager) <= static_cast<size_t>(_config.maxConstraints);
}

void ResidualMILP::Solve(Manager* manager, float initialCost) {
    ResidualMILPBuilder builder(manager);
    size_t constraintCount = CountConstraints(manager);
    MILPModel model = builder.Build(initialCost, _config.includeCuts, _config.maxConstraints);
    MILPResult result = _solver->Solve(model, _config.timeLimit);

    NodeTrace& trace = manager->GetTrace();
    trace.MILP(model.objective.size(), constraintCount, model.rows.size() - constraintCount, result);
    if (result.status == MILPStatus::FAILED) {
        trace.Message("MILP failed: " + result.message);
        return;
    }

    if (result.solutions > 0 && result.value < manager->getUpperBound()) {
        std::vector<Variable*> solution;
        builder.ExtractSolution(result, solution);
        manager->UpdateBounds(manager->getLowerBound(), static_cast<float>(result.value), solution, true);
    }

    // Fixing keeps only what can improve the UB, so an infeasible residual proves the UB for this node.
    if (result.status == MILPStatus::INFEASIBLE)
        manager->setLowerBound(manager->getUpperBound());
    else if (result.hasBound && result.bound > manager->getLowerBound())
        manager->setLowerBound(static_cast<float>(result.bound));
}

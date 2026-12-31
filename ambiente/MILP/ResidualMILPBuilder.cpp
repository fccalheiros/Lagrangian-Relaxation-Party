#include "ResidualMILPBuilder.h"

ResidualMILPBuilder::ResidualMILPBuilder(LagrangianManager* manager) : _manager(manager) {}

MILPModel ResidualMILPBuilder::Build(float initialCost, bool includeCuts, size_t maxRows) {
    MILPModel model;
    model.objectiveOffset = initialCost;
    AddColumns(model);
    AddPartitionRows(model);
    AddNonDualizedRows(model);
    if (includeCuts)
        AddCutRows(model, maxRows);
    return model;
}

// Priced-out variables also enter: without them the result would not hold for the whole node.
void ResidualMILPBuilder::AddColumns(MILPModel& model) {
    size_t count = static_cast<size_t>(_manager->getActiveVariablesCount())
        + static_cast<size_t>(_manager->getPricedOutVariablesCount());
    _columns.clear();
    _columnIndex.clear();
    _columns.reserve(count);
    _columnIndex.reserve(count);
    model.objective.reserve(count);

    VariableIterator it, end;
    _manager->GetActiveVariablesRange(it, end);
    AddColumnRange(model, it, end);
    _manager->GetPricedOutVariablesRange(it, end);
    AddColumnRange(model, it, end);
}

void ResidualMILPBuilder::AddColumnRange(MILPModel& model, VariableIterator it, VariableIterator end) {
    for (; it != end; it++) {
        _columnIndex[*it] = static_cast<int>(_columns.size());
        _columns.push_back(*it);
        model.objective.push_back((*it)->getCost());
    }
}

// Partition constraints do not store their variables, so the rows are filled from the columns.
// A row left empty makes the model infeasible, as it should.
void ResidualMILPBuilder::AddPartitionRows(MILPModel& model) {
    for (Constraint* constraint : _manager->_constraints) {
        MILPRow row;
        row.sense = constraint->getDirection();
        row.rhs = constraint->getRHS();
        model.rows.push_back(row);
    }
    for (size_t column = 0; column < _columns.size(); column++) {
        for (Constraint* constraint : _columns[column]->_constraints) {
            MILPRow& row = model.rows[constraint->_index];
            row.columns.push_back(static_cast<int>(column));
            row.coefficients.push_back(1.0);
        }
    }
}

void ResidualMILPBuilder::AddNonDualizedRows(MILPModel& model) {
    for (Constraint* constraint : _manager->_constraintsND)
        model.rows.push_back(CreateRow(constraint));
}

void ResidualMILPBuilder::AddCutRows(MILPModel& model, size_t maxRows) {
    for (Constraint* cut : _manager->_cuts) {
        if (model.rows.size() >= maxRows)
            return;
        MILPRow row = CreateRow(cut);
        // With so few variables left the cut can no longer be violated.
        if (static_cast<double>(row.columns.size()) > row.rhs)
            model.rows.push_back(row);
    }
}

MILPRow ResidualMILPBuilder::CreateRow(Constraint* constraint) const {
    MILPRow row;
    row.sense = constraint->getDirection();
    row.rhs = constraint->getRHS();
    for (Variable* var : constraint->_variables) {
        std::unordered_map<Variable*, int>::const_iterator found = _columnIndex.find(var);
        if (found == _columnIndex.end())
            continue;
        row.columns.push_back(found->second);
        row.coefficients.push_back(1.0);
    }
    return row;
}

void ResidualMILPBuilder::ExtractSolution(const MILPResult& result, std::vector<Variable*>& solution) const {
    solution.clear();
    for (size_t column = 0; column < result.solution.size(); column++)
        if (result.solution[column] > 0.5)
            solution.push_back(_columns[column]);
}

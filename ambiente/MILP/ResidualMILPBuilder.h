#pragma once

#include <unordered_map>
#include <vector>

#include "../LagrangianManager.h"
#include "MILPSolver.h"

// Builds a MILP with the variables of a node not fixed to zero and maps its solution back to them.
class ResidualMILPBuilder {
private:
    LagrangianManager* _manager;
    std::vector<Variable*> _columns;                  // column -> variable
    std::unordered_map<Variable*, int> _columnIndex;  // variable -> column

    void AddColumns(MILPModel& model);
    void AddColumnRange(MILPModel& model, VariableIterator it, VariableIterator end);
    void AddPartitionRows(MILPModel& model);
    void AddNonDualizedRows(MILPModel& model);
    void AddCutRows(MILPModel& model, size_t maxRows);
    // Row of a constraint that stores its variables; only those with a column enter.
    MILPRow CreateRow(Constraint* constraint) const;

public:
    explicit ResidualMILPBuilder(LagrangianManager* manager);

    // Cuts only take the rows left below maxRows.
    MILPModel Build(float initialCost, bool includeCuts, size_t maxRows);

    // Variables at one; those fixed to one by branching are not included.
    void ExtractSolution(const MILPResult& result, std::vector<Variable*>& solution) const;
};

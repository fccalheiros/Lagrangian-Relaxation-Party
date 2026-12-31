#pragma once

#include <vector>

#include "../Constraint.h"

struct MILPRow {
    std::vector<int> columns;
    std::vector<double> coefficients;
    ConstraintSign sense = ConstraintSign::Equal;
    double rhs = 0.0;
};

// Minimization model with binary columns only.
struct MILPModel {
    std::vector<double> objective;   // one cost per column
    std::vector<MILPRow> rows;
    double objectiveOffset = 0.0;    // cost of the variables already fixed to one
};

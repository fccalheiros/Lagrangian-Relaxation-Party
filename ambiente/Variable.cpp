#include "Variable.h"

Variable::Variable(float cost, int name, short int coveredConstraints, float lagrangianCost) :
    _name(name),
    _cost(cost),
    _lagrangianCost(lagrangianCost),
    _coveredConstraints(coveredConstraints) {
}

Variable::Variable(Variable* v) :
    Variable(v->_cost, v->_name, v->_coveredConstraints, 0.0f) {
}

Variable* Variable::CopyAndClean(Variable* v) {

    if (v == nullptr) {
        v = new Variable(this);
    }
    else {

        v->_name = _name;
        v->_cost = _cost;
        v->_coveredConstraints = _coveredConstraints;

        /*
         * Reset transient optimization state.
         */
        v->_lagrangianCost = 0.0f;
        v->_isFixedToZero = false;

        if (_isPricedOut) {
            v->setPricedOut();
        }
        else {
            v->unsetPricedOut();
        }
    }

    v->_constraints.reserve(_constraints.size());

    return v;
}

void Variable::Print(std::ostream& out) const {
    out << "x" << _name << " : " << _cost << " : " << _lagrangianCost << std::endl;
}

void Variable::addConstraint(Constraint* constraint) {

    if (_constraints.size() == _constraints.capacity()) {
        size_t newCapacity = _constraints.capacity() * 2 + 1;
        _constraints.reserve(newCapacity);
    }
    _constraints.push_back(constraint);
}
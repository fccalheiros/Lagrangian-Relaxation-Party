#ifndef VARIABLE_H
#define VARIABLE_H

#include <vector>
#include <ostream>

class Constraint;

using ConstraintIterator = std::vector<Constraint*>::iterator;

class Variable {

private:


    // State flags used by fixing and pricing procedures.

    bool _isFixedToZero = false;
    bool _isPricedOut = false;
    bool _shouldBeCommitted = false;

    //Number of currently covered constraints.
    short int _coveredConstraints = 0;

public:

    int _name = 0;
    float _cost = 0.0f;

    //Lagrangian cost in the current iteration.
    float _lagrangianCost = 0.0f;

    // Constraints containing this variable.
    std::vector<Constraint*> _constraints;

public:

    Variable() = default;

    Variable(float cost, int name = 0, short int coveredConstraints = 0, float lagrangianCost = 0.0f);

    Variable(Variable* v);

    virtual ~Variable() = default;

    // Copies structural data while resetting temporary optimization state.
    virtual Variable* CopyAndClean(Variable* v);

    // Writes a one-line description of the variable.
    virtual void Print(std::ostream& out) const;

    int getName() const {
        return _name;
    }

    float getCost() const {
        return _cost;
    }

    float getLagrangianCost() const {
        return _lagrangianCost;
    }

    void setName(int s) {
        _name = s;
    }

    void setCost(float cost) {
        _cost = cost;
    }

    void setLagrangianCost(float cost) {
        _lagrangianCost = cost;
    }

    void addConstraint(Constraint* constraint);

    void initializeLagrangianCost() {
        _lagrangianCost = _cost;
    }

    void FixToZero() {
        _isFixedToZero = true;
    }

    void UnFix() {
        _isFixedToZero = false;
    }

    bool IsFixed() const {
        return  _isFixedToZero;
    }

    bool IsActive() const {
        return !_isFixedToZero && !_isPricedOut;
    }

    void setPricedOut() {
        _isPricedOut = true;
    }

    void unsetPricedOut() {
        _isPricedOut = false;
    }

    bool IsPricedOut() const {
        return _isPricedOut;
    }

    void logicalPriceIn() {
        _shouldBeCommitted = true;
        _isPricedOut = false;
        _isFixedToZero = false;
    }

    void logicalPriceOut() {
        _shouldBeCommitted = true;
        _isPricedOut = true;
        _isFixedToZero = false;
    }

    void logicalFix() {
        _shouldBeCommitted = true;
        _isPricedOut = false;
        _isFixedToZero = true;
    }

    void ClearCommitMark() {
        _shouldBeCommitted = false;
    }

    bool ShouldBeCommitted() const {
        return _shouldBeCommitted;
    }

    // The commit mark is shared by all pending moves; the state flags tell their destination.
    bool IsMarkedForPriceIn() const {
        return _shouldBeCommitted && IsActive();
    }

    bool IsMarkedForPriceOut() const {
        return _shouldBeCommitted && _isPricedOut;
    }

    bool IsMarkedForFixing() const {
        return _shouldBeCommitted && _isFixedToZero;
    }

    void reserveConstraints(int i) {
        _constraints.reserve(i);
    }

    void setCoveredConstraints(int i) {
        _coveredConstraints = static_cast<short int>(i);
    }

    int getCoveredConstraints() const {
        return _coveredConstraints;
    }

    void addCoveredConstraints(int i) {
        _coveredConstraints += static_cast<short int>(i);
    }

    void ResetCoveredConstraints() {
        _coveredConstraints = static_cast<short int>(_constraints.size());
    }

    void GetConstraintRange(ConstraintIterator& begin, ConstraintIterator& end) {
        begin = _constraints.begin();
        end = _constraints.end();
    }

    virtual bool Intersect(Variable* varBase) {
        return false;
    }

    bool operator==(const Variable& v) const {
        return _name == v._name;
    }

    bool operator==(const Variable* v) const {
        return _name == v->_name;
    }
};

struct VariablePartitionPolicy {

    void OnMoveToFixed(Variable* v) {
        v->FixToZero();
        v->unsetPricedOut();
    }

    void OnMoveToActive(Variable* v) {
        v->UnFix();
        v->unsetPricedOut();
    }

    void OnMoveToPricedOut(Variable* v) {
        v->setPricedOut();
        v->UnFix();
    }

    void OnCommit(Variable* v) {
        v->ClearCommitMark();
    }

    bool IsActive(Variable* v) const {
        return v->IsActive();
    }

    bool IsFixed(Variable* v) const {
        return v->IsFixed();
    }

    bool IsPricedOut(Variable* v) const {
        return v->IsPricedOut();
    }
};


template <class T> struct  CoverageEfficiencyComparator {
public:
    CoverageEfficiencyComparator() {}

    bool  operator() (Variable* v1, Variable* v2) {
        // Deve verificar se v1 e v2 sao "ativas" 
        float cost1 = v1->_lagrangianCost / v1->getCoveredConstraints();
        float cost2 = v2->_lagrangianCost / v2->getCoveredConstraints();

        if (cost1 < cost2) {
            if (cost2 > 0)
                return true;
        }
        else if (cost2 < cost1) {
            if (cost1 < 0)
                return true;
        }
        else if (v1->_name < v2->_name)
            return true;

        return false;
    }

};


template <class T = Variable*> struct  LessCost {
public:

    bool  operator() (Variable* v1, Variable* v2) {

        float cost1 = v1->_cost;
        float cost2 = v2->_cost;

        if (cost1 < cost2) return true;

        if (cost1 == cost2)
            if (v1->_name < v2->_name) return true;

        return false;
    }

};

template <class T = Variable*> struct  GreaterCost {
public:

    bool  operator() (Variable* v1, Variable* v2) {
        float cost1 = v1->_cost;
        float cost2 = v2->_cost;

        if (cost1 > cost2) return true;

        if (cost1 == cost2)
            if (v1->_name < v2->_name) return true;

        return false;
    }

};

template <class T = Variable*> struct  CompareLagrangian {
public:

    bool  operator() (Variable* v1, Variable* v2) {

        // Deve verificar se v1 e v2 sao "ativas" 
        float cost1 = v1->_lagrangianCost;
        float cost2 = v2->_lagrangianCost;

        if (cost1 < cost2) return true;

        if (cost1 == cost2)
            if (v1->_name < v2->_name) return true;

        return false;
    }

};

struct NonPositiveLagrangian {
    bool operator() (const Variable* v) const { return v->_lagrangianCost <= 0; }
};

template <class T = Variable*> struct  NotCompareLagrangian {
public:

    bool  operator() (Variable* v1, Variable* v2) {
        float cost1 = v1->_lagrangianCost;
        float cost2 = v2->_lagrangianCost;

        if (cost1 > cost2) return true;

        if (cost1 == cost2)
            if (v1->_name < v2->_name) return true;

        return false;
    }

};



#endif

#ifndef _CONSTRAINT_H
#define _CONSTRAINT_H

#include "Variable.h"
#include <algorithm>
#include <iostream>



enum class ConstraintSign {
	LowerEqual = 1,  // ?
	Equal = 2,  // =
	GreaterEqual = 3   // ?
};

typedef std::vector<Variable*>::iterator VariableIterator;

class Constraint {

public:

	std::vector <Variable *> _variables;
	float _lagrangian;
	short int _index;

protected:

	float _rhs;
	ConstraintSign _sense;
	bool _deleted;
	bool _covered;
	unsigned int _key;


public:

	Constraint();
	Constraint(float rhs, ConstraintSign sign, float ml, int varCount);          // Alterada... apaguei os valores default que estão no cpp
	Constraint(Constraint* r);

	virtual Constraint* CopyAndClean(Constraint* r);

	virtual ~Constraint();

	virtual float getCoefficient(Variable* var);
	virtual void InsertVariable(Variable* var, float coef);
	void  RemoveVariable(VariableIterator & it);

	float getIntercession(std::vector <Variable*>& sol);

	int Degree();

	void Print(FILE* fp = stdout);
	void PrintBeasley();
	virtual void Print() { std::cout << "Base Class Constraint dont implement Print Method." << std::endl; };

	void SortVariablesByName();
	void ConstraintIterators(VariableIterator& begin, VariableIterator& end);
	void CleanUpConstraint();
	// Removes, in one pass, the variables that satisfy the predicate; keeps the order of the others.
	template <class Predicate> void RemoveVariablesIf(Predicate predicate) {
		_variables.erase(std::remove_if(_variables.begin(), _variables.end(), predicate), _variables.end());
	}


	float getRHS() const  { return _rhs; }
	ConstraintSign  getDirection()  const { return _sense; }
	float getLagrangian() const { return _lagrangian; }
	unsigned int getKey() const { return _key; }
	// Sum of the variable names: a cheap filter before comparing two cuts.
	void ComputeKey();

	void setRHS(float rhs) { _rhs = rhs; }
	bool setDirection(ConstraintSign dir);
	void setLagrangian(float ml);

	void LogicalDelete()  { _deleted = true; }
	bool LogicalDeleted() const { return _deleted; }

	void Cover()      { _covered = true;  }
	void Uncover()    { _covered = false; }
	bool IsCovered() const { return _covered;  }
	virtual bool Compare(Constraint* other);
};

template <class T> struct  CompareNames  {
public:
	CompareNames() { }

	bool operator() (Variable* v1, Variable* v2) {
		if (v1->_name < v2->_name)
			return true;
		return false;
	}

};

struct IsFixedVariable {
	bool operator() (Variable* v) const { return v->IsFixed(); }
};

// True for a variable in some logically deleted constraint.
struct InDeletedConstraint {
	bool operator() (Variable* v) const {
		for (Constraint* c : v->_constraints)
			if (c->LogicalDeleted())
				return true;
		return false;
	}
};
#endif



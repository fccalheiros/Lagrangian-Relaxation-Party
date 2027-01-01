#ifndef _LagrangianManager_H
#define _LagrangianManager_H

#include <stdio.h>
#include <iostream>
#include <vector>
#include <algorithm>
#include <string>
#include <sstream>
#include <unordered_map>

#include "Variable.h"
#include "Constraint.h"
#include "Manager.h"
#include "Configuration.h"

typedef std::vector<Constraint*>::iterator ConstraintIterator;

// ============================================================
// LagrangianManager
// ============================================================
class LagrangianManager : public Manager {

public:
    // ========================================================
    // Counters
    // ========================================================
    double _nonZeroCount = 0;

protected:

    // Hooks
    virtual void ReadProblem(char* arq) {}
    virtual void CreateProblem() {}
    virtual void PostProblemCreationPriceOut() {}
    virtual void InsertVariableIntoConstraint(Variable* var1) {}

    void FinalizeProblemCreation();

private:
    // Copies one variable into manager m, linking it to m's constraints and incumbent; returns the copy.
    Variable* CopyVariableTo(LagrangianManager* m, VariableIterator source);
    // Fills m's non-dualized constraints with the copies of this manager's variables in them.
    void RelinkConstraintsND(LagrangianManager* m, const std::unordered_map<Variable*, Variable*>& copies);
    // Removes from the non-dualized constraints the variables a branch to one deletes,
    // moving the branch variable to the right-hand side.
    void RemoveBranchFromConstraintsND(Variable* branchVariable);

public:
    // ========================================================
	// Constructors / Initialization
    // ========================================================
    LagrangianManager(Configuration* config,
        std::shared_ptr<ParallelSorter> sorter,
        ObjectiveSense  direction = ObjectiveSense ::MINIMIZE,
        size_t max_sort_depth = 4,
		size_t estimated_variable_count = 50000
    );

    LagrangianManager(LagrangianManager* m);

    LagrangianManager* CopyAndClean(Manager* m = nullptr, bool dropFixed = true, bool keepPricedOut = false) override;

    virtual ~LagrangianManager();

    // ========================================================
    // Services to the solver
    // ========================================================
    void ResetLagrangianCosts();

    // Hook called at the start of each iteration.
    virtual void CustomProcessing() {}

    inline bool OptimalFound() override {
        return ((getUpperBound() - getLowerBound()) < _config->problem.optimalityGap);
    }
    inline ObjectiveSense getDirection() const { return getObjectiveSense(); }

    // ========================================================
	// B&B utilities
    // ========================================================
    virtual void SetVariableForBranch(Variable* v, short int value) override;
	virtual float ComputeChildPriority(Variable* v, short int value, float lowerBound) const override {
		float priority = value == 0 ?  (std::max)(- v->_lagrangianCost, 0.0f) : (std::max)(v->_lagrangianCost, 0.0f);
        return ( lowerBound + priority );
    }
    
    // ========================================================
    // Parallel execution control
    // ========================================================
    // ========================================================
    // Memory / lifecycle
    // ========================================================
    void GenerateProblem(char* arq) override;

    void CleanUpProblem();
    void CleanUp();
    void Restart() override;

    // ========================================================
    // Debug / output
    // ========================================================
    void ImprimeLP(FILE* saida);
    std::string PrintLP();
    void PrintLP(std::string filename);
    void PrintSolution() override {};

    inline virtual std::string DefaultFilePrefix() override { return "LagrangianManager"; }


    static float GetMaxLagrangian(VariableSet sol) {
        VariableIterator it = std::max_element(sol.begin(), sol.end(), CompareLagrangian<Variable*>());
        return (*it)->_lagrangianCost;
    }

};

#endif

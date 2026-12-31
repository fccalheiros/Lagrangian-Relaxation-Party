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
#include "Solver.h"

typedef std::vector<Constraint*>::iterator ConstraintIterator;

// ============================================================
// LagrangianManager
// ============================================================
class LagrangianManager : public Manager {

public:
    // ========================================================
    // Core data
    // ========================================================

    std::vector<Constraint*> _constraintsND;

    // ========================================================
    // Counters
    // ========================================================
    int _countConstraintsND;


    double _nonZeroCount = 0;

protected:
    
    // ========================================================
    // Internal logic
    // ========================================================
    void UpdateBounds(float valRelaxado, float valHeuristica,
        std::vector<Variable*>& solHeu, bool resHeuristica);

    void ResetLagrangianCosts();

    // After columns are priced in, the stored LB may no longer hold: replaces it by the bound of the
    // enlarged problem, or restarts the multipliers when that bound dropped too much. A restart solves
    // the relaxation again, so the rest of the iteration works with the zero multipliers.
    void ReviseLowerBoundAfterPricing(VariableSet& relaxedSolution, float& relaxedValue, float initialCost);

    // Hooks
    virtual void ReadProblem(char* arq) {}
    virtual void CreateProblem() {}
    virtual void PostProblemCreationPriceOut() {}
    virtual void InsertVariableIntoConstraint(Variable* var1) {}
    virtual void CustomProcessing() {}
    // Called after the primal heuristic strictly improves the incumbent.
    virtual void OnIncumbentImproved(float value) {}

    void FinalizeProblemCreation();

private:
    // Best relaxed value known to hold for the whole problem, not only for the active variables.
    float _bestValidLowerBound = 0.0f;
    // Some iteration of the current Solve produced a bound that holds only for the active variables.
    bool _hasUnvalidatedIteration = false;

    // Runs column generation and, when columns enter, takes the bound of the enlarged problem.
    bool PriceInColumns(VariableSet& relaxedSolution, float& relaxedValue, float initialCost, bool force);
    // Keeps the best bound that holds for the whole problem; returns whether this iteration's bound does.
    bool RecordValidatedBound(float relaxedValue);
    // Exhausted iterations always stop; otherwise optimality counts only for a validated bound.
    bool ShouldStop(bool lastIteration, bool validated, bool columnsAdded);

    // The node is still open and its residual problem fits the MILP limits.
    bool CanCallMILP();
    // Solves the residual problem with the MILP solver and updates the bounds and the incumbent.
    void SolveResidualMILP(float initialCost);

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
    LagrangianManager(Configuration* config, std::shared_ptr<ParallelSorter> sorter, ObjectiveSense direction = ObjectiveSense::MINIMIZE);

    LagrangianManager(Configuration* config,
        Solver* solver,
        std::shared_ptr<ParallelSorter> sorter,
        ObjectiveSense  direction = ObjectiveSense ::MINIMIZE,
        size_t max_sort_depth = 4,
		size_t estimated_variable_count = 50000
    );

    LagrangianManager(LagrangianManager* m);

    LagrangianManager* CopyAndClean(Manager* m = nullptr, bool dropFixed = true, bool keepPricedOut = false) override;

    virtual ~LagrangianManager();

    // ========================================================
    // Solve
    // ========================================================
    virtual void Solve(float InitialCost, float KnownBound) override;

    inline bool OptimalFound() override {
        return ((getUpperBound() - getLowerBound()) < _config->lagrangian.stopGap);
    }
    inline ObjectiveSense getDirection() const { return getObjectiveSense(); }

    // ========================================================
    // Insert / Remove
    // ========================================================
    void InsertConstraintND(Constraint* restricao);

    void RemoveConstraintND(ConstraintIterator& it);

    // ========================================================
    // Ranges
    // ========================================================
    void GetNDConstraintRange(ConstraintIterator& begin, ConstraintIterator& end);

    // ========================================================
    // Access
    // ========================================================
    Constraint* getConstraintND(int i);

    // ========================================================
	// B&B utilities
    // ========================================================
    virtual void SetVariableForBranch(Variable* v, short int value) override;
	virtual float ComputeChildPriority(Variable* v, short int value) const override {
		float priority = value == 0 ?  (std::max)(- v->_lagrangianCost, 0.0f) : (std::max)(v->_lagrangianCost, 0.0f);
        return ( getLowerBound() + priority ); 
    }
    
    // ========================================================
    // Parallel execution control
    // ========================================================
    // ========================================================
    // Memory / lifecycle
    // ========================================================
    void ReleaseRuntimeResources() override;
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
    virtual void FinalStats() override;
    inline double TotalRunTime() const override { return _solver->TotalRunTime(); }

    inline virtual std::string DefaultFilePrefix() override { return "LagrangianManager"; }


    static float GetMaxLagrangian(VariableSet sol) {
        VariableIterator it = std::max_element(sol.begin(), sol.end(), CompareLagrangian<Variable*>());
        return (*it)->_lagrangianCost;
    }

public:
    // ========================================================
    // Iterators helpers
    // ========================================================
    template <class _Function>
    _Function for_each_non_dualized_constraint(_Function __f) {
        ConstraintIterator begin, end;
        GetNDConstraintRange(begin, end);
        ConstraintVisitor<Constraint*, _Function> tmp =
            for_each(begin, end, ConstraintVisitor<Constraint*, _Function>(__f));
        return tmp._f;
    }

};

#endif

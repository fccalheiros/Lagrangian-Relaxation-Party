#pragma once

#include <atomic>
#include <algorithm>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "Variable.h"
#include "PartitionedVector.h"
#include "ParallelSort.h"
#include "TraceWriter.h"

class Configuration;

using VariableVector = PartitionedVector<Variable*, VariablePartitionPolicy>;
using VariableIterator = VariableVector::iterator;

// =====================
// Helper functor wrapper
// =====================
template<class Tp, class _Function>
struct ConstraintVisitor {
public:
    ConstraintVisitor(_Function f) : _f(f) {}

    void operator()(Tp& constraint) {
        _f(constraint);
    }

    _Function _f;
};

enum class ObjectiveSense {
    MAXIMIZE,
    MINIMIZE
};

// Largest problem something accepts, such as the MILP; the default accepts none.
struct ProblemLimits {
    int maxVariables = -1;
    int maxConstraints = -1;
};

class Manager
{
protected:

    Configuration* _config;

    ObjectiveSense _sense;

    float _upperBound;
    float _lowerBound;

    std::atomic<bool> _finalizationRequested;

    NodeTrace _trace;

    std::vector<Variable*> _incumbentSolution;

    // Copies of the variables fixed to one by branching, from the root to this node.
    std::vector<Variable*> _branchFixedToOne;

    // Sorting control
    size_t _max_sort_depth;
    std::shared_ptr<ParallelSorter> _sorter;

    // Called after UpdateBounds strictly improves the incumbent.
    virtual void OnIncumbentImproved(float value) {}

public:

    // Problem variables, partitioned into active, fixed-to-zero and priced-out ranges.
    VariableVector _variables;

    int _variableCount;
    int _countFixed;
    int _countFixedPartial;

    std::vector<Constraint*> _constraints;

    int _countConstraints;

    // Constraints kept in the subproblem instead of being dualized.
    std::vector<Constraint*> _constraintsND;

    int _countConstraintsND;

    std::vector<Constraint*> _cuts;

    int _cutsInserted;
    int _cutsFound;
    int _cutsRemoved;

    Manager(Configuration* config,
        ObjectiveSense sense = ObjectiveSense::MINIMIZE,
        std::shared_ptr<ParallelSorter> sorter = nullptr,
        size_t max_sort_depth = 4);

    virtual ~Manager();

    // =====================================================
    // Core interface
    // =====================================================

    virtual Manager* CopyAndClean(Manager* manager = nullptr, bool dropFixed = true, bool keepPricedOut = false) = 0;

    virtual void GenerateProblem(char* inputFile) = 0;

    // Deletes the variables, constraints and cuts owned by this manager.
    virtual void ReleaseRuntimeResources();

    virtual bool OptimalFound() = 0;

    virtual void SetVariableForBranch(Variable* v,short int value) = 0;

    // Priority of the child created by fixing v to value in a node with this lower bound; lower values are explored first.
    virtual float ComputeChildPriority(Variable* v, short int value, float lowerBound) const { return lowerBound; }

    // The variables not fixed to zero and the constraints are within the limits. Cuts are not counted.
    bool Fits(const ProblemLimits& limits) const;

    virtual void PrintSolution() {}

    // Resets the method state so the node can be solved again from scratch.
    virtual void Restart() = 0;

    virtual std::string DefaultFilePrefix() = 0;

    // =====================================================
    // Bounds
    // =====================================================

    void setUpperBound(float ub);

    void setLowerBound(float lb);

    float getUpperBound() const;

    float getLowerBound() const;

    void setPrimalBound(float bound);

    void setDualBound(float bound);

    float getPrimalBound() const;

    float getDualBound() const;

    ObjectiveSense getObjectiveSense() const;

    // Keeps the best bounds and, when the heuristic found a solution, the incumbent.
    void UpdateBounds(float valRelaxado, float valHeuristica,
        std::vector<Variable*>& solHeu, bool resHeuristica);

    // =====================================================
    // Variables
    // =====================================================

    void InsertVariable(Variable* var);

    void RemoveVariable(VariableIterator& it);

    void FixVariable(VariableIterator var);

    void UnfixVariable(VariableIterator var);

    void PriceOutVariable(VariableIterator var);

    void PriceInVariable(VariableIterator var);

    void MarkVariableForPriceIn(VariableIterator var);

    void MarkVariableForPriceOut(VariableIterator var);

    void CommitPriceIn();

    void CommitPriceOut();

    void MarkVariableForFixing(VariableIterator var);

    // Moves the active variables marked for fixing; unlike FixVariable, keeps the active order.
    void CommitFixing();

    int getActiveVariablesCount() const { return _variables.ActiveCount(); }

    int getZeroFixedVariablesCount() const { return _variables.FixedCount(); }

    int getPricedOutVariablesCount() const { return _variables.PricedOutCount(); }

    void GetActiveVariablesRange(VariableIterator& begin, VariableIterator& end);

    void GetZeroFixedVariablesRange(VariableIterator& begin, VariableIterator& end);

    void GetPricedOutVariablesRange(VariableIterator& begin, VariableIterator& end);

    void TestVariableVector();
    void ReportWrongVariable(const char* range, Variable* var);


    // =====================================================
    // Variable sorting utilities
    // =====================================================

    template <class StrictWeakOrdering>
    void NthElementCustom(int rank, StrictWeakOrdering comp) {
        VariableIterator begin, end;
        GetActiveVariablesRange(begin, end);
        if (std::distance(begin, end) > rank) {
            std::nth_element(begin, begin + rank, end, comp);
            std::sort(begin, begin + rank, comp);
        }
        else
            std::sort(begin, end, comp);
    }

    template <class StrictWeakOrdering>
    void SortActiveVariables(StrictWeakOrdering comp, SortMode mode = SortMode::SEQUENTIAL_MERGE) {
        VariableIterator begin, end;
        GetActiveVariablesRange(begin, end);
        _sorter->Sort(begin, end, comp, mode);
    }

    template <class StrictWeakOrdering>
    void SortPricedOutVariables(StrictWeakOrdering comp, SortMode mode = SortMode::SEQUENTIAL_MERGE) {
        VariableIterator begin, end;
        GetPricedOutVariablesRange(begin, end);
        _sorter->Sort(begin, end, comp, mode);
    }

    // Moves the active variables that satisfy pred to the front, sorts only them and returns their count.
    template <class Predicate, class StrictWeakOrdering>
    size_t PartitionAndSortActiveVariables(Predicate pred, StrictWeakOrdering comp, SortMode mode = SortMode::SEQUENTIAL_MERGE) {
        VariableIterator begin, end;
        GetActiveVariablesRange(begin, end);
        VariableIterator middle = std::partition(begin, end, pred);
        _sorter->Sort(begin, middle, comp, mode);
        return static_cast<size_t>(std::distance(begin, middle));
    }

    template <class RandomAccessIterator, class StrictWeakOrdering>
    void pop_heap_t(RandomAccessIterator last, StrictWeakOrdering comp) {
        VariableIterator begin, end;
        GetActiveVariablesRange(begin, end);
        std::pop_heap(begin, last, comp);
    }

    template <class StrictWeakOrdering>
    void make_heap_t(StrictWeakOrdering comp) {
        VariableIterator begin, end;
        GetActiveVariablesRange(begin, end);
        std::make_heap(begin, end, comp);
    }

    template <class StrictWeakOrdering>
    void sort_heap_t(StrictWeakOrdering comp) {
        VariableIterator begin, end;
        GetActiveVariablesRange(begin, end);
        std::sort_heap(begin, end, comp);
    }

    template <class F>
    F for_each_variable(F f) {
        VariableIterator begin, end;
        GetActiveVariablesRange(begin, end);
        return for_each(begin, end, f);
    }

    // =====================================================
    // Constraints
    // =====================================================

    void InsertConstraint(Constraint* restricao);

    void RemoveConstraint(ConstraintIterator& it);

    void MarkConstraintForDeletion(Variable* var);

    void CleanupDeletedConstraints();

    void GetConstraintRange(ConstraintIterator& begin, ConstraintIterator& end);

    Constraint* getConstraint(int i);

    void CoveredConstraints(Variable* var, std::vector<Constraint*>& linhas);

    template <class _Function>
    _Function for_each_constraint(_Function __f) {
        ConstraintIterator begin, end;
        GetConstraintRange(begin, end);
        ConstraintVisitor<Constraint*, _Function> tmp =
            for_each(begin, end, ConstraintVisitor<Constraint*, _Function>(__f));
        return tmp._f;
    }

    // =====================================================
    // Non-dualized constraints
    // =====================================================

    void InsertConstraintND(Constraint* restricao);

    void RemoveConstraintND(ConstraintIterator& it);

    void GetNDConstraintRange(ConstraintIterator& begin, ConstraintIterator& end);

    Constraint* getConstraintND(int i);

    template <class _Function>
    _Function for_each_non_dualized_constraint(_Function __f) {
        ConstraintIterator begin, end;
        GetNDConstraintRange(begin, end);
        ConstraintVisitor<Constraint*, _Function> tmp =
            for_each(begin, end, ConstraintVisitor<Constraint*, _Function>(__f));
        return tmp._f;
    }

    // =====================================================
    // Cuts
    // =====================================================

    void InsertCut(Constraint* constraint);

    void RemoveCut(ConstraintIterator& it);

    void GetCutsRange(ConstraintIterator& begin, ConstraintIterator& end);

    Constraint* getCut(int i);

    template <class _Function>
    _Function for_each_cut(_Function __f) {
        ConstraintIterator begin, end;
        GetCutsRange(begin, end);
        ConstraintVisitor<Constraint*, _Function> tmp =
            for_each(begin, end, ConstraintVisitor<Constraint*, _Function>(__f));
        return tmp._f;
    }

    // =====================================================
    // Incumbent
    // =====================================================

    // Replaces the incumbent with copies of the given variables.
    void StoreIncumbent(const std::vector<Variable*>& solution);

    // Appends a copy of the variable to the incumbent.
    void AddToIncumbent(Variable* var);

    // Gives the incumbent copies the current lagrangian cost of their variables in this node;
    // NaN for a variable that is not in the node, such as one fixed to 1 on the path.
    void RefreshIncumbentLagrangianCosts();

    std::vector<Variable*>& GetIncumbentSolution();

    // Replaces the variables fixed to one on the path with copies of the given ones.
    void StoreBranchFixedToOne(const std::vector<Variable*>& variables);

    // Appends a copy of a variable fixed to one by branching.
    void AddBranchFixedToOne(Variable* var);

    const std::vector<Variable*>& GetBranchFixedToOne() const;

    // =====================================================
    // Output
    // =====================================================

    NodeTrace& GetTrace();

    // =====================================================
    // Finalization
    // =====================================================

    virtual void RequestFinalization();

    bool IsFinalizationRequested() const;
};

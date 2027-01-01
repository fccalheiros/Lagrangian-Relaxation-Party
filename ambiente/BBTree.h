// ============================================================
// BBTree.h
// ============================================================

#ifndef BBTREE_H
#define BBTREE_H

// ============================================================
// Includes
// ============================================================

#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>

#include "BBTreeNode.h"
#include "Variable.h"
#include "Solver.h"
#include "Configuration.h"
#include "Manager.h"

class ResidualMILP;

// ============================================================
// BBTree
// ============================================================
// Branch-and-Bound tree controller.
//
// Responsibilities:
// - Create and manage tree topology
// - Execute nodes
// - Propagate bounds
// - Prune subtrees
// - Coordinate branching decisions
// - Maintain global tree state
// ============================================================

class BBTree {

private:

    struct NodePriorityComparator {

        const BBTree* tree = nullptr;

        NodePriorityComparator() = default;

        NodePriorityComparator(BBTree* t)
            : tree(t) {
        }

        bool operator()(int a, int b) const {
            return tree->_nodes[a]._priority > tree->_nodes[b]._priority;
        }
    };

public:

    // ========================================================
    // Constructors / Destructor
    // ========================================================

    BBTree();

    BBTree(Manager* manager, Solver* solver, Configuration* config);

    ~BBTree();

    // ========================================================
    // Execution
    // ========================================================

    void GO();

	void ExecuteNode(int node, ResidualMILP& milp);

    void PrepareNodeExecution(int node);

    void FinalizeNodeExecution(int node);

    // ========================================================
    // Bounds
    // ========================================================

    inline float getUpperBound() {
        return _nodes[0]._upperBound;
    }

    inline float getLowerBound() {
        return _nodes[0]._lowerBound;
    }

    inline bool IsOptimal() {
        return _nodes[0]._optimalFound;
    }

    float evaluateLowerBound(int node);

    float evaluateUpperBound(int node);

    // ========================================================
    // Output
    // ========================================================

    // Writes the tree as JSON, one node per line, ordered by index.
    void Print(std::string filename, std::string instance);

    // The tree as JSON; multiline is the tree file layout, otherwise a single line.
    std::string TreeJson(std::string instance, bool multiline);

    inline int NodesExecuted() const {
        return _nodesExecuted;
    }

protected:

    // ========================================================
    // Tree execution control
    // ========================================================

    short int _currentNode = 0;

    short int _nodesCount = 0;

    short int _nodesExecuted = 0;

    SearchAlgorithm _branchStrategy = SearchAlgorithm::NONE;

    // ========================================================
    // Tree data
    // ========================================================

    std::vector<BBTreeNode> _nodes;

    std::priority_queue<int,std::vector<int>, NodePriorityComparator > _priorityOpenNodes;

    Configuration* _config = nullptr;

	// ========================================================
    // Parallel execution control
    // ========================================================
    
    std::vector<std::thread> _workers;

    std::mutex _treeMutex;

    std::condition_variable _cv;
    
    bool _stopWorkers = false;
    
    int _activeWorkers = 0;

protected:

    // ========================================================
	// Main execution steps
    // ========================================================

    void GOSequential();

    void GOParallel();

	void WorkerExecutionLoop();
    
    // ========================================================
    // Branching control
    // ========================================================

    bool MoveToNextOpenNode();

    bool ShouldBranchNode(int node);

    void BranchNode(int node);
    
    void ScheduleChildren(int node);

    Variable* ChooseBranchVariable(int node);

    bool CheckGlobalOptimality();

    void UpdateNodePriority(int node);

    // ========================================================
    // Node operations
    // ========================================================

    // Nothing proved the node yet and nobody asked it to stop.
    bool IsOpen(int node) const;

    // The relaxation and the MILP both prove lower bounds: the node keeps the best one.
    void RaiseLowerBound(int node, float bound);

    // Size at which the relaxation hands the node to the MILP.
    ProblemLimits StopLimits(const ResidualMILP& milp) const;

    // A node still open that fits the limits goes to the MILP before being branched.
    bool ShouldCallMILP(int node, const ResidualMILP& milp) const;

    // Gives the node to the MILP; if it stays open, the relaxation goes on with the iterations left.
    void SolveResidual(int node, ResidualMILP& milp, bool ended);

    void TraceIncumbent(int node);

    void ProcessNodeCompletion(int node);

    // ========================================================
    // Pruning and bound propagation
    // ========================================================

    void PropagateBoundsToRoot(int nodeIndex);

	void UpdateAncestorIncumbent(BBTreeNode* node, BBTreeNode* father, float UB);

    inline void pruneSubTree(BBTreeNode* node);

    void pruneSubTree(int node);

    void reBoundSubtree(int node);

    bool optimalFound(int node) {
        if (node < 0) return false;
        return _nodes[node]._optimalFound;
    }

    // ========================================================
    // Tree navigation
    // ========================================================

    inline short int getFather(int node);

    inline BBTreeNode* getFather(BBTreeNode* node);

    // ========================================================
    // Node lifecycle
    // ========================================================

    inline int createEmptyNode(int father);

    inline void ReleaseNodeRuntime(int node);

    inline void ReleaseNodeRuntime(BBTreeNode* node);

    // ========================================================
    // Output helpers
    // ========================================================

    void PrintNodeStart(int node);

    void PrintNodeStats(int node);

    void SetFantasyNumber(int node, int& number);

private: 

    void SetBranchStrategy();

    auto CreateTreeLock(const char* section)
    {
        return AccumulatedScopedTimer::ProfileLockContention(_treeMutex,"BB",section);
    }

};

#endif

#include "BBTree.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

#include "Time.h"
#include "MILP/ResidualMILP.h"
// ============================================================
// Constructors / Destructor
// ============================================================

BBTree::BBTree() :
    _priorityOpenNodes(NodePriorityComparator(this))
{
    _nodes.reserve(static_cast<int>(std::pow(2, 5)));
    createEmptyNode(-1);
}

BBTree::BBTree(Manager* manager, Solver* solver, Configuration* config)
    : _config(config),
      _priorityOpenNodes(NodePriorityComparator(this))
{
    SetBranchStrategy();
    _nodes.reserve(_config->branchAndBound.maxNodes);
    createEmptyNode(-1);
    _nodes[0].Attach(manager, solver);
	_priorityOpenNodes.push(0);
}

void BBTree::SetBranchStrategy() {
    _branchStrategy = _config->branchAndBound.searchAlgorithm;
}

BBTree::~BBTree()
{
    for (size_t i = 1; i < _nodes.size(); i++) {
        delete _nodes[i]._manager;
		_nodes[i]._manager = nullptr;

        delete _nodes[i]._solver;
        _nodes[i]._solver = nullptr;
    }

    _nodes.clear();
    std::priority_queue<int, std::vector<int>, NodePriorityComparator> empty(NodePriorityComparator(this));
	_priorityOpenNodes.swap(empty);

}

// ============================================================
// Main execution
// ============================================================

void BBTree::GO()
{
    if (_config->branchAndBound.threads > 0)
        GOParallel();
    else
        GOSequential();
}

void BBTree::GOSequential()
{
    ResidualMILP milp(_config->milp, _config->problem.optimalityGap);

    while (true) {

        if ( ! MoveToNextOpenNode() )
			break;

        ExecuteNode(_currentNode, milp);
	

        if ( CheckGlobalOptimality() ) {
            break;
		}

        if ( ShouldBranchNode(_currentNode) ) {
			BranchNode(_currentNode);
        }
    }

}

void BBTree::GOParallel()
{
    _stopWorkers = false;
    int threads = _config->branchAndBound.threads;

    for (int i = 0; i < threads; i++)
    {
        _workers.emplace_back(&BBTree::WorkerExecutionLoop, this);
    }

    _cv.notify_all();

    for (auto& worker : _workers)
    {
        worker.join();
    }

    _workers.clear();

}

void BBTree::WorkerExecutionLoop()
{
    ResidualMILP milp(_config->milp, _config->problem.optimalityGap);

    while (true)
    {
        int node = -1;
        // ============================================
		// get next node with lock
        // ============================================
        {
            auto lock = CreateTreeLock(__func__);

            _cv.wait(lock, [&]()
                {
                    return !_priorityOpenNodes.empty() || _stopWorkers;
                });

            if (_stopWorkers)
                return;

            while (!_priorityOpenNodes.empty())
            {
                int candidate = _priorityOpenNodes.top();
                _priorityOpenNodes.pop();

                if (_nodes[candidate]._state == NodeState::OPEN)
                {
                    node = candidate;
                    _activeWorkers++;
                    break;
                }
            }

            // Only pruned nodes were left in the queue: stop if no other worker can schedule new ones.
            if (node < 0) {
                if (_activeWorkers == 0) {
                    _stopWorkers = true;
                    _cv.notify_all();
                }
                continue;
            }
        }

        // ============================================
        // Execution without locking
        // ============================================

        ExecuteNode(node, milp);

        {
            auto lock = CreateTreeLock(__func__);

            if (CheckGlobalOptimality())
            {
                _stopWorkers = true;
            }
            else if (ShouldBranchNode(node))
            {
                BranchNode(node);
            }
            _activeWorkers--;

            // ========================================
            // Global termination condition
            // ========================================

            if (_priorityOpenNodes.empty() && _activeWorkers == 0)
            {
                _stopWorkers = true;
            }
        }

        _cv.notify_all();
    }
}

// ============================================================
// Node execution
// ============================================================

void BBTree::PrepareNodeExecution(int node)
{
    auto lock = CreateTreeLock(__func__);
    Variable* v = nullptr;

    // ========================================================
    // Create node problem
    // ========================================================
	_nodes[node]._startTime = Timer::CurrentDateTimeMs();
    if (node != 0) {
        int father = getFather(node);
        v = _nodes[father]._branchVariable;
        _nodes[node].Attach(_nodes[father]._manager->CopyAndClean(NULL, true, _config->columnGeneration.keepPricedOutInChildren),
                            _nodes[father]._solver->getNew());
        _nodes[node]._manager->SetVariableForBranch(v,_nodes[node]._value);
		_nodes[node]._upperBound = getUpperBound();
        _nodes[node]._state = NodeState::EXECUTING;
        PrintNodeStart(node);
        ReleaseNodeRuntime(father);
    }
    else {
        _nodes[node]._state = NodeState::EXECUTING;
        PrintNodeStart(node);
    }
    _nodes[node]._manager->setPrimalBound(_nodes[node]._upperBound);
}

void BBTree::FinalizeNodeExecution(int node)
{
    auto lock = CreateTreeLock(__func__);

    // ========================================================
    // Store node results
    // ========================================================
    if (_nodes[node]._state == NodeState::EXECUTING)
        _nodes[node]._state = NodeState::EXECUTED;
    _nodesExecuted++;
    _nodes[node]._lowerBound = std::max(_nodes[node]._lowerBound, _nodes[node]._manager->getLowerBound());
    _nodes[node]._upperBound = _nodes[node]._manager->getUpperBound();
    _nodes[node]._optimalFound = (_nodes[node]._upperBound - _nodes[node]._lowerBound) < _config->problem.optimalityGap;
    _nodes[node]._originalBound = _nodes[node]._manager->getPrimalBound();
    _nodes[node]._totalRunTime = _nodes[node]._solver->TotalRunTime();
	_nodes[node]._endTime = Timer::CurrentDateTimeMs();

    // ========================================================
    // Releasing runtime resources
    // ========================================================
    ReleaseNodeRuntime(node);
    ReleaseNodeRuntime(getFather(node));
    ProcessNodeCompletion(node);
}

void BBTree::ExecuteNode(int node, ResidualMILP& milp)
{
    PrepareNodeExecution(node);

    Solver* solver = _nodes[node]._solver;
    solver->Start();
    bool ended = solver->Solve(_nodes[node]._initialCost, StopLimits(milp));
    RaiseLowerBound(node, _nodes[node]._manager->getLowerBound());
    if (ShouldCallMILP(node, milp))
        SolveResidual(node, milp, ended);
    solver->Finish();
    TraceIncumbent(node);

    FinalizeNodeExecution(node);
    PrintNodeStats(node);
}

bool BBTree::IsOpen(int node) const
{
    Manager* manager = _nodes[node]._manager;
    return (manager->getUpperBound() - _nodes[node]._lowerBound) >= _config->problem.optimalityGap
        && !manager->IsFinalizationRequested();
}

void BBTree::RaiseLowerBound(int node, float bound)
{
    auto lock = CreateTreeLock(__func__);
    _nodes[node]._lowerBound = std::max(_nodes[node]._lowerBound, bound);
}

ProblemLimits BBTree::StopLimits(const ResidualMILP& milp) const
{
    if (_config->milp.enabled && _config->milp.callStrategy == MILPCallStrategy::WITHIN_LIMITS)
        return milp.Limits();
    return ProblemLimits();
}

bool BBTree::ShouldCallMILP(int node, const ResidualMILP& milp) const
{
    return _config->milp.enabled && IsOpen(node) && _nodes[node]._manager->Fits(milp.Limits());
}

void BBTree::SolveResidual(int node, ResidualMILP& milp, bool ended)
{
    Manager* manager = _nodes[node]._manager;
    float initialCost = _nodes[node]._initialCost;

    RaiseLowerBound(node, milp.Solve(manager, initialCost));
    if (!ended && IsOpen(node))
        _nodes[node]._solver->Solve(initialCost, ProblemLimits());
}

void BBTree::TraceIncumbent(int node)
{
    Manager* manager = _nodes[node]._manager;
    manager->RefreshIncumbentLagrangianCosts();
    manager->GetTrace().Variables("is", manager->GetIncumbentSolution());
}

// ============================================================
// Branching control
// ============================================================

bool BBTree::MoveToNextOpenNode() 
{
    if (_branchStrategy != SearchAlgorithm::NONE) {
       
        while (!_priorityOpenNodes.empty()) {
            int node = _priorityOpenNodes.top();
            _priorityOpenNodes.pop();
            if (_nodes[node]._state != NodeState::OPEN) {
                continue;
            }
            _currentNode = node;
            return true;
        }
        return false;
	}
	return false;
}

void BBTree::ScheduleChildren(int node) {
    int left = _nodes[node]._leftSon;
    int right = _nodes[node]._rightSon;

	// NONE means no B&B at all, so we do not schedule children.
    if (_branchStrategy != SearchAlgorithm::NONE) {
        if (left >= 0)  _priorityOpenNodes.push(left);
        if (right >= 0) _priorityOpenNodes.push(right);
	}
}

void BBTree::BranchNode(int node)
{
    assert(!_nodes[node].HasChild());

    Variable* v = ChooseBranchVariable(node);
    _nodes[node]._branchVariable = v;

    int left = createEmptyNode(node);
    _nodes[node]._leftSon = left;
    _nodes[left]._value = 1;
    _nodes[left]._initialCost = v->_cost + _nodes[node]._initialCost;

    int right = createEmptyNode(node);
    _nodes[node]._rightSon = right;
    _nodes[right]._value = 0;
    _nodes[right]._initialCost = _nodes[node]._initialCost;

	ScheduleChildren(node);
}

bool BBTree::ShouldBranchNode(int node)
{
    if (_nodes[node]._state == NodeState::PRUNED)
		return false;

    if (_nodes[node]._optimalFound) 
        return false;

    if (_nodes[node]._depth >= _config->branchAndBound.maxDepth)
        return false;

    if (_nodesCount + 2 > _config->branchAndBound.maxNodes)
        return false;

    return true;
}

Variable* BBTree::ChooseBranchVariable(int node)
{
    return _nodes[node]._solver->ChooseBranchVariable();
}

// ============================================================
// Stop criteria and bound propagation
// ============================================================

void BBTree::ProcessNodeCompletion(int node) {

    if (_nodes[node]._optimalFound)
        pruneSubTree(node);

    if (_nodes[node]._state == NodeState::PRUNED)
        ReleaseNodeRuntime(node);

    PropagateBoundsToRoot(node);

    if (!CheckGlobalOptimality()) {
        reBoundSubtree(0);
    }

}

void BBTree::PropagateBoundsToRoot(int nodeIndex)
{
    BBTreeNode* node = &(_nodes[nodeIndex]);
    BBTreeNode* father = getFather(node);
    float UB = node->_upperBound;

    while (father != NULL) {

        UpdateAncestorIncumbent(node, father, UB);

        if ((UB - father->_lowerBound) < _config->problem.optimalityGap) {
            father->_optimalFound = true;
            pruneSubTree(father);
        }
        if (optimalFound(father->_leftSon) && optimalFound(father->_rightSon)) {
            father->_optimalFound = true;
        }
        node = father;
        father = getFather(father);

    }
}

void BBTree::UpdateAncestorIncumbent(BBTreeNode* node, BBTreeNode* father, float UB) {

    if (UB < father->_upperBound) {
        father->_upperBound = UB;
        father->_manager->StoreIncumbent(node->_manager->GetIncumbentSolution());
        if (node->_value == 1)
            father->_manager->AddToIncumbent(father->_branchVariable);
    }

}

bool BBTree::CheckGlobalOptimality() {
    return ( getUpperBound() - getLowerBound() ) < _config->problem.optimalityGap;
}

void BBTree::UpdateNodePriority(int node) {
    if (_branchStrategy == SearchAlgorithm::BFS) {
        _nodes[node]._priority = static_cast<float>(_nodes[node]._depth + _nodesCount / 1E6f);
        return;
    }
    if ( _branchStrategy == SearchAlgorithm::DFS) {
        _nodes[node]._priority = static_cast<float>(-(_nodes[node]._depth - 1.0f/(_nodesCount+1))) ;
        return;
	}
    if ( _branchStrategy == SearchAlgorithm::BEST_BOUND) {
        int father = getFather(node);
        float priority = 0.0f;
        if (father >= 0) {
            priority = _nodes[father]._lowerBound;
        }
        _nodes[node]._priority = priority + 0.001f * static_cast<float>(_nodes[node]._depth);
        return;
	}
    if (_branchStrategy == SearchAlgorithm::CUSTOM) {
        int father = getFather(node);
        if (father >= 0) {
            Variable* v = _nodes[father]._branchVariable;
            short int value = _nodes[node]._value;
            _nodes[node]._priority = _nodes[father]._manager->ComputeChildPriority(v, value, _nodes[father]._lowerBound);
            return;
        }
    }
    _nodes[node]._priority = 0.0f;
}

// ============================================================
// Tree navigation
// ============================================================

BBTreeNode* BBTree::getFather(BBTreeNode* node)
{
    int n = node->_father;
    if (n < 0)
        return NULL;
    return &_nodes[n];
}

short int BBTree::getFather(int node)
{
    return _nodes[node]._father;
}

// ============================================================
// Tree maintenance
// ============================================================

int BBTree::createEmptyNode(int father)
{
    BBTreeNode n(_config);
    n._father = father;
    if (father >= 0) 
        n._depth = _nodes[father]._depth + 1;
    n._index = _nodesCount;
    _nodes.push_back(n);
    _nodesCount++;
    UpdateNodePriority(n._index);
	return _nodesCount - 1;
}

void BBTree::pruneSubTree(BBTreeNode* node)
{
    pruneSubTree(node->_index);
}

void BBTree::pruneSubTree(int node)
{
    if (node > 0) {
        if (_nodes[node]._state == NodeState::PRUNED)
            return;
        if (_nodes[node]._state != NodeState::EXECUTING)
            ReleaseNodeRuntime(node);
        if (_nodes[node]._state != NodeState::EXECUTED) {
            _nodes[node]._state = NodeState::PRUNED;
            if (_nodes[node]._manager != nullptr) {
                _nodes[node]._manager->RequestFinalization();
            }
        }
        pruneSubTree(_nodes[node]._leftSon);
        pruneSubTree(_nodes[node]._rightSon);
    }
}

void BBTree::reBoundSubtree(int node)
{
    if (node < 0)
        return;

    float UB = getUpperBound();
    if ((UB - _nodes[node]._lowerBound) < _config->problem.optimalityGap) {
        _nodes[node]._optimalFound = true;
        pruneSubTree(node);
    }
    else {
        reBoundSubtree(_nodes[node]._leftSon);
        reBoundSubtree(_nodes[node]._rightSon);
        if (optimalFound(_nodes[node]._leftSon) && optimalFound(_nodes[node]._rightSon))
            _nodes[node]._optimalFound = true;
    }
}


void BBTree::ReleaseNodeRuntime(int node)
{
    if (node >= 0) {
        if (_nodes[node]._manager == nullptr)
            return;
        if (_nodes[node]._optimalFound) {
			_nodes[node]._manager->ReleaseRuntimeResources();
            return;
		}
        if ( (_nodes[node]._leftSon > 0) && (_nodes[node]._rightSon > 0) ) {
            if (_nodes[_nodes[node]._leftSon]._state != NodeState::OPEN
                && _nodes[_nodes[node]._rightSon]._state != NodeState::OPEN) {
                _nodes[node]._manager->ReleaseRuntimeResources();
            }
        }
    }
}

void BBTree::ReleaseNodeRuntime(BBTreeNode* node)
{
    if (node != NULL)
        ReleaseNodeRuntime(node->_index);
}

// ============================================================
// Bound evaluation
// ============================================================

float BBTree::evaluateLowerBound(int node)
{
    if (node < 0)
        return static_cast<float>(_config->numerical.minusInfinity);

    float lbl = evaluateLowerBound(_nodes[node]._leftSon);
    float lbr = evaluateLowerBound(_nodes[node]._rightSon);
    float lb = (lbl < lbr ? lbl : lbr);

    return (lb > _nodes[node]._lowerBound ? lb : _nodes[node]._lowerBound);
}

float BBTree::evaluateUpperBound(int node)
{
    if (node < 0)
        return static_cast<float>(_config->numerical.plusInfinity);

    float ubl = evaluateUpperBound(_nodes[node]._leftSon);
    float ubr = evaluateUpperBound(_nodes[node]._rightSon);
    float ub = (ubl > ubr ? ubl : ubr);

    return (ub < _nodes[node]._upperBound ? ub : _nodes[node]._upperBound);
}

// ============================================================
// Output
// ============================================================

void BBTree::PrintNodeStart(int node) {

    NodeTrace& trace = _nodes[node]._manager->GetTrace();
    if (node == 0) {
        trace.RootStart();
        return;
    }
    int father = getFather(node);
    Variable* v = _nodes[father]._branchVariable;
    trace.Attach(_nodes[father]._manager->GetTrace().GetWriter(), node);
    trace.NodeStart(father, v->_name, v->_cost, _nodes[node]._value, _nodes[node]._initialCost);
}

void BBTree::PrintNodeStats(int node) {

    if (_nodes[node]._manager != nullptr)
        _nodes[node]._manager->GetTrace().NodeEnd(_nodes[node]._upperBound, _nodes[node]._lowerBound, _nodes[node]._optimalFound);
}

static const char* NodeStateToString(NodeState state)
{
    switch (state) {
        case NodeState::OPEN:      return "OPEN";
        case NodeState::EXECUTING: return "EXECUTING";
        case NodeState::EXECUTED:  return "EXECUTED";
        case NodeState::PRUNED:    return "PRUNED";
    }
    return "UNKNOWN";
}

void BBTree::Print(std::string filename, std::string instance)
{
    std::ofstream file(filename);
    file << TreeJson(instance, true) << std::endl;
}

std::string BBTree::TreeJson(std::string instance, bool multiline)
{
    const char* newLine = multiline ? "\n" : "";
    const char* indent = multiline ? "  " : "";
    const char* nodeIndent = multiline ? "    " : "";

    int number = 1;
    SetFantasyNumber(0, number);

    std::ostringstream out;
    out << "{" << newLine;
    out << indent << "\"instance\": \"" << instance << "\"," << newLine;
    out << indent << "\"search\": \"" << SearchAlgorithmToString(_branchStrategy) << "\"," << newLine;
    out << indent << "\"nodes\": [" << newLine;
    for (size_t i = 0; i < _nodes.size(); i++) {
        const BBTreeNode& n = _nodes[i];
        out << nodeIndent << "{ \"id\": " << n._index;
        if (n._index == 0) out << ", \"father\": null";
        else               out << ", \"father\": " << n._father;
        out << ", \"children\": [";
        if (n._leftSon >= 0)  out << n._leftSon;
        if (n._rightSon >= 0) out << (n._leftSon >= 0 ? ", " : "") << n._rightSon;
        out << "], \"depth\": " << n._depth << ", \"column\": " << n._fantasyNumber;
        if (n._index == 0) out << ", \"fixedValue\": null";
        else               out << ", \"fixedValue\": " << n._value;
        if (n._branchVariable != NULL)
            out << ", \"branchVariable\": { \"id\": " << n._branchVariable->_name << ", \"cost\": " << n._branchVariable->_cost << " }";
        else
            out << ", \"branchVariable\": null";
        out << ", \"initialCost\": " << n._initialCost
            << ", \"nodeUpperBound\": " << n._originalBound
            << ", \"upperBound\": " << n._upperBound
            << ", \"lowerBound\": " << n._lowerBound
            << ", \"optimal\": " << (n._optimalFound ? "true" : "false")
            << ", \"state\": \"" << NodeStateToString(n._state) << "\""
            << ", \"runTime\": " << n._totalRunTime << " }"
            << (i + 1 < _nodes.size() ? "," : "") << newLine;
    }
    out << indent << "]" << newLine;
    out << "}";
    return out.str();
}

void BBTree::SetFantasyNumber(int node, int& number)
{
    if (node < 0) {
        number--;
        return;
    }
    if (_nodes[node]._state == NodeState::OPEN) {
        number--;
        return;
    }

    int left = _nodes[node]._leftSon;
    int right = _nodes[node]._rightSon;
    SetFantasyNumber(left, number);
    number++;
    _nodes[node]._fantasyNumber = number;
    number++;
    SetFantasyNumber(right, number);
}

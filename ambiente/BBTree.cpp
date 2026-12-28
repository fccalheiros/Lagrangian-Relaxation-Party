#include "BBTree.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

#include "Time.h"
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
    while (true) {

        if ( ! MoveToNextOpenNode() )
			break;

        ExecuteNode(_currentNode);
	

        if ( CheckGlobalOptimality() ) {
            break;
		}

        if ( ShouldBranchNode(_currentNode) ) {
			BranchNode(_currentNode);
        }
    }

	PrintBranchAndBoundFinalStats();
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

    PrintBranchAndBoundFinalStats();
}

void BBTree::WorkerExecutionLoop()
{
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

        ExecuteNode(node);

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
    _nodes[node]._lowerBound = _nodes[node]._manager->getLowerBound();
    _nodes[node]._upperBound = _nodes[node]._manager->getUpperBound();
    _nodes[node]._optimalFound = _nodes[node]._manager->OptimalFound();
    _nodes[node]._originalBound = _nodes[node]._manager->getPrimalBound();
    _nodes[node]._totalRunTime =_nodes[node]._manager->TotalRunTime();
	_nodes[node]._endTime = Timer::CurrentDateTimeMs();

    // ========================================================
    // Releasing runtime resources
    // ========================================================
    ReleaseNodeRuntime(node);
    ReleaseNodeRuntime(getFather(node));
    ProcessNodeCompletion(node);
}

void BBTree::ExecuteNode(int node)
{
    
    PrepareNodeExecution(node);

    _nodes[node]._manager->Solve(_nodes[node]._initialCost, _nodes[node]._upperBound);

	FinalizeNodeExecution(node);

    PrintNodeStats(node);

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

        if ((UB - father->_lowerBound) < _config->lagrangian.stopGap) {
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
    return ( getUpperBound() - getLowerBound() ) < _config->lagrangian.stopGap;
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
            _nodes[node]._priority = _nodes[father]._manager->ComputeChildPriority(v, value);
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
    if ((UB - _nodes[node]._lowerBound) < _config->lagrangian.stopGap) {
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
    
    _nodes[node].ClearOutputStream();
    std::stringstream& ss = _nodes[node].GetOutputStream();
	if (node != 0) {
        Variable* v = _nodes[getFather(node)]._branchVariable;
        ss << std::endl << std::endl;
        ss << std::string(64, '-') << std::endl;
        ss << "   Starting new node: " << node;
        ss << " [Thread "<< std::this_thread::get_id() << "] " << Timer::CurrentDateTimeMs() << std::endl;
        ss << "   Father node:       " << _nodes[node]._father << std::endl;
        ss << "   Branch Variable:   " << v->_name << " Cost: " << v->_cost << std::endl;
        ss << "   Branch Value :     " << _nodes[node]._value << std::endl;
        ss << "   Initial Cost:      " << _nodes[node]._initialCost << std::endl;
        ss << std::string(64, '-') << std::endl;
    }
    else {
        ss << std::endl;
        ss << std::string(64, '-') << std::endl;
        ss << "   Starting root node" << " [Thread "<< std::this_thread::get_id() << "] " << Timer::CurrentDateTimeMs() << std::endl;
        ss << std::string(64, '-') << std::endl;
    }

}

void BBTree::PrintNodeStats(int node) {

    std::stringstream ss;
    ss << _nodes[node].GetOutputStream().str();
    if (_nodes[node]._manager != nullptr) {
        ss << _nodes[node]._manager->GetOutputStream().str();
    }

    ss << std::string(64, '-') << std::endl;
    ss << "   End node execution: " << node << " [Thread "<< std::this_thread::get_id() << "] " << Timer::CurrentDateTimeMs() << std::endl;

    if (node != 0) {
        Variable* v = _nodes[getFather(node)]._branchVariable;
        ss << "   Father node: " << _nodes[node]._father << std::endl;
        ss << "   Branch Variable: " << v->_name << std::endl
           << "   Cost: " << v->_cost << std::endl
           << "   Branch Value : " << _nodes[node]._value << std::endl;
    }
    ss << "   Optimality Proved?  " << _nodes[node]._optimalFound << std::endl;
    ss << "   Upper Bound: " << _nodes[node]._upperBound
       << " --- Lower Bound: " << _nodes[node]._lowerBound << std::endl;
    ss << std::string(64, '-') << std::endl;

    std::lock_guard<std::mutex> lock(_printNodeStatsMutex);

    std::cout << ss.str();

    _nodes[node].ClearOutputStream();
    if (_nodes[node]._manager != nullptr) {
        _nodes[node]._manager->ClearOutputStream();
    }
}

void BBTree::PrintBranchAndBoundFinalStats() {
    std::stringstream ss;
    ss << Print();
    ss << std::endl << std::endl;
    ss << "Number of Nodes: " << _nodesExecuted << std::endl;

    if (_nodes[0]._optimalFound) {
        ss << "Branch End - Optimality proved : " << _nodes[0]._upperBound << std::endl;
    }
    else {
        ss << "Branch End - Optimality not proved - Best Bound: " << _nodes[0]._upperBound << std::endl;
        ss << "Lower Bound: " << evaluateLowerBound(0) << std::endl;
    }
    std::cout << ss.str();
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
    int number = 1;
    SetFantasyNumber(0, number);

    std::ofstream file(filename);
    file << "{" << std::endl;
    file << "  \"instance\": \"" << instance << "\"," << std::endl;
    file << "  \"search\": \"" << SearchAlgorithmToString(_branchStrategy) << "\"," << std::endl;
    file << "  \"nodes\": [" << std::endl;
    for (size_t i = 0; i < _nodes.size(); i++) {
        const BBTreeNode& n = _nodes[i];
        file << "    { \"id\": " << n._index;
        if (n._index == 0) file << ", \"father\": null";
        else               file << ", \"father\": " << n._father;
        file << ", \"children\": [";
        if (n._leftSon >= 0)  file << n._leftSon;
        if (n._rightSon >= 0) file << (n._leftSon >= 0 ? ", " : "") << n._rightSon;
        file << "], \"depth\": " << n._depth << ", \"column\": " << n._fantasyNumber;
        if (n._index == 0) file << ", \"fixedValue\": null";
        else               file << ", \"fixedValue\": " << n._value;
        if (n._branchVariable != NULL)
            file << ", \"branchVariable\": { \"id\": " << n._branchVariable->_name << ", \"cost\": " << n._branchVariable->_cost << " }";
        else
            file << ", \"branchVariable\": null";
        file << ", \"initialCost\": " << n._initialCost
             << ", \"nodeUpperBound\": " << n._originalBound
             << ", \"upperBound\": " << n._upperBound
             << ", \"lowerBound\": " << n._lowerBound
             << ", \"optimal\": " << (n._optimalFound ? "true" : "false")
             << ", \"state\": \"" << NodeStateToString(n._state) << "\""
             << ", \"runTime\": " << n._totalRunTime << " }"
             << (i + 1 < _nodes.size() ? "," : "") << std::endl;
    }
    file << "  ]" << std::endl;
    file << "}" << std::endl;
}

std::string BBTree::Print()
{
    int number = 1;
    std::string str = "";
    SetFantasyNumber(0, number);
    PrintBFS(0, str);
    return str;
}

void BBTree::PrintBFS(int node, std::string& output)
{
    if (node < 0)
        return;

    if ( _nodes[node]._state == NodeState::OPEN)
        return;

    std::stringstream work;

    work << output;
    work << "Fantasy Number: " << _nodes[node]._fantasyNumber << std::endl;
    work << "Index:"           << _nodes[node]._index        
         << " Left: "          << _nodes[node]._leftSon 
         << " Right: "         << _nodes[node]._rightSon << std::endl;

    if (_nodes[node]._branchVariable != NULL) {
        work << "Branch Variable: " << _nodes[node]._branchVariable->_name << std::endl;
		work << "Value:" 		    << _nodes[node]._branchVariable->_cost << std::endl;
    }
    else {
        work << "Branch Variable : NULL"  << std::endl;
        work << "Value: 0"                << std::endl;
    }

    work << "UB: "  << _nodes[node]._originalBound  << std::endl;
    work << "LB: "  << _nodes[node]._lowerBound     << std::endl;

    work << "Optimal found: " << _nodes[node]._optimalFound                    << std::endl;
    work << "Executed: "      << (_nodes[node]._state == NodeState::EXECUTED)  << std::endl;
    work << "Pruned: "        << (_nodes[node]._state == NodeState::PRUNED)    << std::endl;
    work << "Run Time: "      << _nodes[node]._totalRunTime                    << std::endl;
	//work << "Start Time: "    << _nodes[node]._startTime  
    //     << " End Time: "     << _nodes[node]._endTime << std::endl;
    work << std::string(64,'-') << std::endl;

    output = work.str();

    PrintBFS(_nodes[node]._leftSon, output);
    PrintBFS(_nodes[node]._rightSon, output);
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

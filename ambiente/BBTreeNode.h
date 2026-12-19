#ifndef BBTREENODE_H
#define BBTREENODE_H

#include <sstream>

#include "Configuration.h"
#include "LagrangianManager.h"
#include "Solver.h"
// ============================================================
// Forward declarations
// ============================================================

class Variable;

// ============================================================
// BBTreeNode
// ============================================================
// Represents a single node in the Branch-and-Bound tree.
//
// Responsibilities:
// - Store local bounds
// - Store branching decision
// - Store execution/pruning state
// - Hold manager/algorithm instances associated with the node
// - Keep tree topology information
// ============================================================

enum class NodeState {
    OPEN,
    EXECUTING,
    EXECUTED,
    PRUNED
};

class BBTreeNode {

    friend class BBTree;

public:

    // ========================================================
    // Constructors / Destructor
    // ========================================================

    BBTreeNode() = default;
	
	explicit BBTreeNode(Configuration* config)
	{
        _lowerBound = static_cast<float>(config->numerical.minusInfinity);
        _upperBound = static_cast<float>(config->numerical.plusInfinity);
	}

    BBTreeNode(const BBTreeNode& other)
        : _father(other._father),
          _leftSon(other._leftSon),
          _rightSon(other._rightSon),
          _index(other._index),
          _fantasyNumber(other._fantasyNumber),
          _depth(other._depth),
          _upperBound(other._upperBound),
          _lowerBound(other._lowerBound),
          _initialCost(other._initialCost),
          _originalBound(other._originalBound),
          _priority(other._priority),
          _optimalFound(other._optimalFound),
          _state(other._state),
          _totalRunTime(other._totalRunTime),
          _manager(other._manager),
          _solver(other._solver),
          _branchVariable(other._branchVariable),
          _value(other._value),
          _startTime(other._startTime),
          _endTime(other._endTime) 
    {
        _outputStream.str(other._outputStream.str());
        _outputStream.clear();
    }

    BBTreeNode& operator=(const BBTreeNode& other) {
        if (this == &other) {
            return *this;
        }

        _father = other._father;
        _leftSon = other._leftSon;
        _rightSon = other._rightSon;
        _index = other._index;
        _fantasyNumber = other._fantasyNumber;
        _depth = other._depth;
        _upperBound = other._upperBound;
        _lowerBound = other._lowerBound;
        _initialCost = other._initialCost;
        _originalBound = other._originalBound;
        _priority = other._priority;
        _optimalFound = other._optimalFound;
        _state = other._state;
        _totalRunTime = other._totalRunTime;
		_startTime = other._startTime;
		_endTime = other._endTime;
        _manager = other._manager;
        _solver = other._solver;
        _branchVariable = other._branchVariable;
        _value = other._value;
        _outputStream.str(other._outputStream.str());
        _outputStream.clear();
        return *this;
    }

    ~BBTreeNode() = default; 

    // ========================================================
    // State helpers
    // ========================================================

    inline bool HasChild() const {
        return (_leftSon != -1 || _rightSon != -1);
    }

    bool ReachedFinalState() const {
        return _state == NodeState::EXECUTED || _state == NodeState::PRUNED;
	}

    std::stringstream& GetOutputStream() {
        return _outputStream;
    }

    void ClearOutputStream() {
        _outputStream.str("");
        _outputStream.clear();
    }

    // ========================================================
    // Problem instances
    // ========================================================

    // Stores the node's manager/solver pair and links them in both directions.
    void Attach(LagrangianManager* manager, Solver* solver) {
        _manager = manager;
        _solver = solver;
        _manager->SetSolver(_solver);
        _solver->SetManager(_manager);
    }

protected:

    // ========================================================
    // Tree topology
    // ========================================================

    short int _father = 0;

    short int _leftSon = -1;
    short int _rightSon = -1;

    short int _index = 0;
    short int _fantasyNumber = 0;

	short int _depth = 0;

    // ========================================================
    // Bounds
    // ========================================================

    float _upperBound = 0.0f;
    float _lowerBound = 0.0f;

    float _initialCost = 0.0f;
    float _originalBound = 0.0f;

	float _priority = 0.0f;

    // ========================================================
    // Execution state
    // ========================================================

    bool _optimalFound = false;

	NodeState _state = NodeState::OPEN;

    // ========================================================
    // Statistics
    // ========================================================

    double _totalRunTime = 0.0;

    std::stringstream _outputStream;

	std::string _startTime;

	std::string _endTime;

    // ========================================================
    // Problem instances
    // ========================================================

    LagrangianManager* _manager = nullptr;
    Solver* _solver = nullptr;

    // ========================================================
    // Branching information
    // ========================================================

    Variable* _branchVariable = nullptr;

    short int _value = 1;
};

#endif

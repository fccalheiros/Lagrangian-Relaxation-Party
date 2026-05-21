#ifndef GRAFO_H
#define GRAFO_H

#include <list>
#include <map>
#include <vector>


#include "Variable.h"
#include "restricao_hash.h"

class LagrangianManager;

/*
 * Auxiliary structure used by graph traversal algorithms.
 */
struct GraphNode {

    // Node depth during DFS traversal
    short int _level = -1;

    // Parent node index in DFS tree
    short int _parent = -1;
};

class Graph {

protected:

    // Maps variables to their internal graph indices
    std::map<Variable*, int, lessVariavel<Variable*>> _variableToIndex;

    // Auxiliary information associated with graph nodes
    std::vector<GraphNode> _nodeInfo;
    
	// Graph nodes indexed by internal identifier
    std::vector<Variable*> _nodes;

    // DFS traversal path
    std::list<int> _dfsPath;

    // Adjacency list structure
    std::vector<std::vector<int>> _edges;

    // Indicates that the adjacency structure must be resized
    bool _hasExpanded = false;

    // Returns the number of adjacent nodes
    inline int GetNodeDegree(int node) const {
        return static_cast<int>(_edges[node].size());
    }

    // Checks whether an edge exists between two nodes
    bool HasEdge(int node1, int node2) const;

public:

    Graph();
    Graph(int size);
    ~Graph() = default;

    void InsertNode(Variable* node);

    void InsertEdge(int node1, int node2);
    void InsertEdge(Variable* node1, Variable* node2);

    void FindCliques(LagrangianManager* manager, int minimum = 3);
    void FindOddHoles(LagrangianManager* manager);

    void Print();
    void PrintNodes();
    void PrintDFS();

private: 
    void DFS(int node);
    inline void EnsureEdgeCapacity() {
        if (_hasExpanded) {
            _edges.resize(_nodeInfo.capacity());
            _hasExpanded = false;
        }
    }

};

#endif
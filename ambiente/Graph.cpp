#include "Graph.h"
#include "Constraint.h"
#include "LagrangianManager.h"

typedef std::map<Variable*, int, lessVariavel<Variable*>>::iterator VariableNodeIterator;

/*************************************************/
/*                  Graph                        */
/*************************************************/

Graph::Graph(int size) {
    _nodes.reserve(size);
    _edges.reserve(size);
}

Graph::Graph() :
    Graph(40) { }

/*************************************************/
/*              Node Insertion                   */
/*************************************************/

void Graph::InsertNode(Variable* node) {

    _nodes.push_back(node);
    _variableToIndex[node] = static_cast<int>(_nodes.size()-1);
    _nodeInfo.emplace_back();
    _hasExpanded = true;
}

/*************************************************/
/*              Edge Insertion                   */
/*************************************************/

void Graph::InsertEdge(int node1, int node2) {

    EnsureEdgeCapacity();
    _edges[node1].push_back(node2);
    _edges[node2].push_back(node1);
}

void Graph::InsertEdge(Variable* node1, Variable* node2) {
	InsertEdge(_variableToIndex[node1],_variableToIndex[node2]);
}

/*************************************************/
/*                 Utilities                     */
/*************************************************/


bool Graph::HasEdge(int node1, int node2) const {

	for (size_t edgeIndex = 0; edgeIndex < GetNodeDegree(node1) ; edgeIndex++) {
        if (_edges[node1][edgeIndex] == node2) {
            return true;
        }
    }

    return false;
}

/*************************************************/
/*                    DFS                        */
/*************************************************/

void Graph::DFS(int node) {

    int nodeIndex;
    int nextLevel;
    int adjacentNode;

    std::list<int> queue;

    std::vector<bool> visited(_nodes.size());
    for (nodeIndex = 0; nodeIndex < _nodes.size(); nodeIndex++) {
        visited[nodeIndex] = false;
        _nodeInfo[nodeIndex]._parent = -1;
        _nodeInfo[nodeIndex]._level  = -1;
    }

    _dfsPath.erase(_dfsPath.begin(), _dfsPath.end());

    queue.push_front(node);

    _nodeInfo[node]._level = 0;

    while (!queue.empty()) {

        _dfsPath.push_back(node);
        visited[node] = true;
        queue.pop_front();
        nextLevel = _nodeInfo[node]._level + 1;
		int adjacencyCount = GetNodeDegree(node);
        
		for (nodeIndex = 0; nodeIndex < adjacencyCount; nodeIndex++) {

            adjacentNode = _edges[node][nodeIndex];
            if (!visited[adjacentNode]) {
                _nodeInfo[adjacentNode]._level  = nextLevel;
                _nodeInfo[adjacentNode]._parent = node;
                queue.push_front(adjacentNode);
            }
        }

        while (!queue.empty()) {
            node = queue.front();
            if (visited[node]) {
                queue.pop_front();
            }
            else {
                break;
            }
        }

    } // while
}

/*************************************************/
/*                   FindCliques                      */
/*************************************************/

/*
 * Iteratively selects high-degree nodes and attempts
 * to build maximal cliques from their neighborhoods.
 */
void Graph::FindCliques(LagrangianManager* manager, int minimum) {

	EnsureEdgeCapacity();

    std::vector<bool> visited(_nodes.size());

    Constraint* cut;

    bool finished = false;

    size_t highestDegree = 0;
    size_t degree;

    int candidateNode;
    int cliqueSize;
    int highestDegreeNode = 0;

    unsigned int node;
    int edgeIndex;

    VariableNodeIterator it;

    for (it = _variableToIndex.begin(); it != _variableToIndex.end(); it++) {
        node = (*it).second;
		degree = GetNodeDegree(node);
        if (degree > 0) {
            visited[node] = false;
            if (degree > highestDegree) {
                highestDegree = degree;
                highestDegreeNode = node;
            }
        }
        else {
            visited[node] = true;
        }
    }

    finished = (highestDegree == 0);

    while (!finished) {
        cut = new Constraint(1, ConstraintSign::LowerEqual, 0.0f, 30);
        cut->InsertVariable(_nodes[highestDegreeNode], 1);
        visited[highestDegreeNode] = true;
        cliqueSize = 1;

		for (edgeIndex = 0; edgeIndex < GetNodeDegree(highestDegreeNode); edgeIndex++) {
            candidateNode = _edges[highestDegreeNode][edgeIndex];
            VariableIterator cutBegin;
            VariableIterator cutEnd;
            bool canInsert = true;
            cut->ConstraintIterators(cutBegin, cutEnd);

            for (; cutBegin != cutEnd; cutBegin++) {
                if (!HasEdge(_variableToIndex[(*cutBegin)], candidateNode)) {
                    canInsert = false;
                    break;
                }
            }

            if (canInsert) {
                cut->InsertVariable(_nodes[candidateNode], 1);
                visited[candidateNode] = true;
                cliqueSize++;
            }
        }

        if (cliqueSize >= minimum) {
            manager->InsertCut(cut);
        }
        else {
            delete cut;
        }

        finished = true;

        for (it = _variableToIndex.begin(); it != _variableToIndex.end(); it++) {

            node = (*it).second;
            if (!visited[node]) {
				highestDegree = GetNodeDegree(node);
                highestDegreeNode = node;
                finished = false;
                break;
            }
        }

    } // while
}

/*************************************************/
/*                Odd Cycle Cut                  */
/*************************************************/

void Graph::FindOddHoles(LagrangianManager* manager) {

    
    int node;
    int adjacentNode;
    int edgeIndex;
    int degree;
    Constraint* cut;

    node = 0;
    DFS(node);

    EnsureEdgeCapacity();
	degree = GetNodeDegree(node);
    for (edgeIndex = 0; edgeIndex < degree; edgeIndex++) {
        adjacentNode = _edges[node][edgeIndex];
        if ((_nodeInfo[adjacentNode]._level > 3) &&
            (_nodeInfo[adjacentNode]._level % 2 == 0) &&
            (adjacentNode > node)) {

            cut = new Constraint(static_cast<float>(static_cast<int>(_nodeInfo[adjacentNode]._level / 2)),
					ConstraintSign::LowerEqual, 0.0f, 30);

            while (adjacentNode >= 0) {
                cut->InsertVariable(_nodes[adjacentNode], 1);
                adjacentNode = _nodeInfo[adjacentNode]._parent;
            }
            manager->InsertCut(cut);
            break;
        }
    }
}

/*************************************************/
/*                  Printing                     */
/*************************************************/

void Graph::Print() {

	EnsureEdgeCapacity();

    std::cout << _nodes.size() << std::endl;

    int nodeIndex = 0;
    int nodeCount = static_cast<int>(_nodes.size());

    std::vector<int>::iterator adjacentIt;
    std::vector<int>::iterator adjacentEnd;

    for (; nodeIndex < nodeCount; nodeIndex++) {
        std::cout << _nodes[nodeIndex]->getName() << " --- ";
        adjacentIt  = _edges[nodeIndex].begin();
        adjacentEnd = _edges[nodeIndex].end();

        for (; adjacentIt != adjacentEnd; adjacentIt++) {
            std::cout << _nodes[*adjacentIt]->getName() << " ";
        }
		std::cout  << GetNodeDegree(nodeIndex) << " " << nodeIndex << " " << nodeCount << std::endl;
    }
}

void Graph::PrintNodes() {
    for (unsigned int nodeIndex = 0; nodeIndex < static_cast<unsigned int>(_nodes.size()); nodeIndex++) {
        std::cout << _nodes[nodeIndex]->getName()<< " "  << _nodeInfo[nodeIndex]._parent<< " ";
    }
    std::cout << std::endl;
}

void Graph::PrintDFS() {

    Print();

    int node;

    std::list<int>::const_iterator it;

    for (it = _dfsPath.begin();
         it != _dfsPath.end();
         it++) {

        node = *it;

        std::cout << _nodes[node]->getName() << " " << node  
		          << " " << _nodeInfo[node]._level << " " << _nodeInfo[node]._parent << std::endl;
    }
}
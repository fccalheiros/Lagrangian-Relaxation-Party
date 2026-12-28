# Output Files

Besides the execution log on the console, each run writes two JSON files. Their names are given by `--sol` and `--tree`; by default they are `<instance>.<search>.sol.json` and `<instance>.<search>.tree.json`.

## Solution

The best solution found, with the instance it solves.

```json
{
  "instance": "w20h20n15i2",
  "grid": { "width": 20, "height": 20 },
  "bestValue": 380,
  "optimal": true,
  "points": [[1, 19], [2, 18], [3, 9]],
  "variables": [
    { "id": 100, "rectangle": [0, 0, 6, 9] },
    { "id": 88, "rectangle": [0, 9, 4, 18] }
  ]
}
```

| Field | Description |
|------------|------------|
| instance | Instance name |
| grid | Grid width and height |
| bestValue | Value of the best solution found |
| optimal | Whether optimality was proved; when false, bestValue is only the best value found |
| points | Instance points as `[x, y]` |
| variables | Variables of the solution: id and rectangle as `[x1, y1, x2, y2]` |

## Branch & Bound Tree

One line per node, ordered by id.

```json
{
  "instance": "w20h20n17i4",
  "search": "BFS",
  "nodes": [
    { "id": 0, "father": null, "children": [1, 2], "depth": 0, "column": 4, "fixedValue": null, "branchVariable": { "id": 175, "cost": 45 }, "initialCost": 0, "nodeUpperBound": 398, "upperBound": 398, "lowerBound": 394.831, "optimal": true, "state": "EXECUTED", "runTime": 0.231189 },
    { "id": 1, "father": 0, "children": [3, 4], "depth": 1, "column": 2, "fixedValue": 1, "branchVariable": { "id": 3050, "cost": 44 }, "initialCost": 45, "nodeUpperBound": 398, "upperBound": 398, "lowerBound": 395.041, "optimal": true, "state": "EXECUTED", "runTime": 0.0955823 }
  ]
}
```

| Field | Description |
|------------|------------|
| instance | Instance name |
| search | Search algorithm of the Branch & Bound |
| id | Node index |
| father | Father node; null at the root |
| children | Child nodes; empty for a leaf |
| depth | Depth in the tree; 0 at the root |
| column | Position of the node in an in-order traversal (left, node, right), useful as a column to draw the tree |
| fixedValue | Value (1 or 0) the node gives to the branch variable of its father; null at the root |
| branchVariable | Variable chosen at this node to create its children, with its cost; null for a leaf |
| initialCost | Sum of the costs of the variables fixed to 1 by branching on the path to the node |
| nodeUpperBound | Upper bound of the node when it finished |
| upperBound | Upper bound after propagation of better solutions found by its descendants |
| lowerBound | Lower bound of the node |
| optimal | Whether optimality was proved for the node's subtree |
| state | `EXECUTED`, or `PRUNED` for a node pruned before it ran |
| runTime | Node run time, in seconds |

The number of nodes reported in the log counts only executed nodes; the tree also lists the pruned ones.

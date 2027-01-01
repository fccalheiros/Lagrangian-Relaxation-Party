# Output Files

Besides a short summary on the console, each run writes three files. Their names are given by `--sol`, `--tree` and `--trace`; by default they are `<instance>.<search>.sol.json`, `<instance>.<search>.tree.json` and `<instance>.<search>.trace.jsonl`.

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

The number of nodes reported in the trace counts only executed nodes; the tree also lists the pruned ones.

## Execution Trace

Everything the run did, written for programs rather than people: [JSON Lines](https://jsonlines.org/), one record per line, each an array of positional fields. The first field is the record type, except for iteration rows, which start with the node number. All records of a node carry its number, so the nodes of a parallel run, which interleave in the file, can be told apart. Fields that change from run to run (thread, clock time, seconds) come last in their records.

```
["vr","3.0.0"]
["cf",{"lagrangian":{"solver":"RGP","maxIterations":800, ... }}]
["pb",20,20,17,11131,9075,4075,4075,324,62648]
["n",0,null,null,null,null,0,31108,"19:01:39.410"]
["s",0,0,1.07361e+09,-1.07361e+09,2,0,4075,4075]
[0,0,0,94,4,[0,450,3882]]
["ic",0,0,450,[[1436,4,8,5,9],[3322,12,13,13,14], ... ]]
[0,1,10.3006,113.168,10,[0,436,3792]]
["e",0,398,394.831,false,31108,"19:01:39.641"]
["be",5,true,398,398.194,0.489792,0.49]
```

### Run

| Record | Fields |
|------------|------------|
| `vr` | Program version |
| `cf` | Effective configuration, in the layout of the configuration file |
| `wn` | Warning text |
| `pb` | Problem size: grid width, grid height, points, original variables, variables after the first and second reductions, starting variables, constraints, non-zero coefficients |
| `pt` | Instance points as `[x, y]`, grid lines on x, grid lines on y |
| `ec` | Constraints eliminated after generation, as `[index, x, y]` |
| `be` | Branch & Bound end: executed nodes, optimal, upper bound, lower bound, seconds, CPU seconds |
| `bs` | Best solution, the [solution](#solution) object on one line |
| `tr` | Tree, the [tree](#branch--bound-tree) object on one line |
| `pf` | Profiling, as `[context, section, calls, counter, total ms, average ms, CPU seconds, percent]` |

### Node

| Record | Fields |
|------------|------------|
| `n` | Node start: node, father, branch variable of the father, its cost, value given to it, initial cost, thread, time. The root has nulls for the four branch fields |
| `e` | Node end: node, upper bound, lower bound, optimal, thread, time |
| `ns` | Node solver statistics: node, iterations, upper bound, lower bound of the relaxation (`e` has the one proved for the node, which may come from the residual MILP), whether these bounds prove the node, cuts found, inserted, removed and left at the end, value gate passes, gap gate passes, maximum fixed ratio, seconds, CPU seconds |
| `rs` | Relaxed solution at the node end: node, variables as `[id, cost, lagrangian cost]` |
| `is` | Incumbent of the node at its end: node, variables as `[id, cost, lagrangian cost]`. The lagrangian cost is the one at the node end; for a variable out of the problem (fixed to 0 or priced out) it is recomputed from the constraint multipliers, without cuts, and it is null for a variable that is not in the node |

### Iteration

An iteration row is `[node, iteration, multiplier sum, relaxed value, cuts, heuristic]`. The heuristic field is `[uncovered, cost, position]`: constraints left uncovered (0 when it found a solution), the cost reached, and how many variables it scanned in the sorted order. When the heuristic ended exactly as in its previous call in the same node, the field is `1`. It is absent when the heuristic did not run.

The remaining records also carry the iteration number after the node.

| Record | Fields |
|------------|------------|
| `s` | State, written only when a value changes: upper bound, lower bound, alpha, fixed variables, active variables, total variables |
| `f` | Fixing: variables fixed, variables considered. Without fields, fixing stopped before considering variables |
| `d2` | Dif2 test: variable, bound with it, selected count, relaxed value |
| `k` | Cuts left after a reduction |
| `ci` | Price-in commit: variables priced in, entry limit of the pricing (null when the solver gives none), and each variable as `[id, cost, lagrangian cost]` |
| `pw` | Watched variables (`--watch`) still priced out at a pricing: entry limit, and each as `[id, lagrangian cost]`. A variable enters when its lagrangian cost is below the limit |
| `co` | Price-out commit: variables priced out |
| `rm` | Lagrangian multipliers reset after pricing |
| `mi` | Residual MILP solved in the node: variables, constraints without the cuts, cuts, status (`optimal`, `infeasible`, `no_improvement` when nothing is better than the upper bound of the node, `time_feasible`, `time_no_solution` or `failed`), value (null without a solution), bound (null when there is none), seconds, and the solver statistics: branch and bound nodes, simplex iterations, solutions found. The solver is `milp.solver` in `cf` |
| `ic` | New incumbent: value, variables as `[id, x1, y1, x2, y2]`, including those fixed to 1 on the path from the root |
| `fr` | Finalization requested by another node |
| `ms` | Free text message |

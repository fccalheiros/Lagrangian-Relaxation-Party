# Configuration Parameters

## Problem

Parameters that depend on the formulation of the problem being solved.

| Parameter | Description |
|------------|------------|
| optimalityGap | Bounds closer than this prove the optimum. It must not exceed the smallest difference between two objective values: 2 for rectangular partitions, whose cost is always a multiple of 2. |

---

## Lagrangian

Parameters related to the Lagrangian relaxation procedure.

| Parameter | Description |
|------------|------------|
| maxIterations | Maximum number of subgradient iterations |
| initialAlpha | Initial alpha parameter |
| changeAlphaIterations | Iterations before alpha update |
| lambda | Subgradient lambda parameter |

### Restart

| Parameter | Description |
|------------|------------|
| enabled | Enables periodic restart |
| iterations | Restart frequency |

---

## Column Generation

Parameters related to column generation and pricing.

| Parameter | Description |
|------------|------------|
| pricingFrequency | Number of iterations between pricing executions. |
| priceOutStrategy | Criterion of the initial price-out (RGP problems): `ABSOLUTE_COST` (default) prices out variables whose cost exceeds `priceOutCutoff`; `COST_PER_CONSTRAINT` prices out variables whose cost divided by the number of covered constraints exceeds `priceOutCutoff`. |
| priceOutCutoff | Cutoff of the initial price-out; its scale depends on `priceOutStrategy`. |
| priceInMarginRatio | Extra price-in margin above the entry limit, as a fraction of the average cost of the relaxed solution variables. Columns inside the margin enter the restricted problem but not the relaxed solution. Default 0. |
| keepPricedOutInChildren | When `true`, a child node starts with the variables that were priced out at the end of its parent; when `false` (default), all non-fixed variables of the parent start active in the child. |

---

## Branch & Bound

Parameters related to tree exploration.

| Parameter | Description |
|------------|------------|
| searchAlgorithm | DFS, BFS, BEST_BOUND, CUSTOM or NONE |
| variableSelection | HIGH_INCUMBENT_COST or LOW_LAGRANGIAN |
| maxDepth | Maximum tree depth |
| maxNodes | Maximum number of explored nodes |
| threads | Number of worker threads |

---

## Fixing

Parameters related to variable fixing heuristics.

| Parameter | Description |
|------------|------------|
| activationGapRatio | Minimum LB/UB ratio required to start variable fixing. |
| fixingStep | Maximum percentage of active variables considered for fixing. |
| maxFixingRatio | Percentage increase applied between fixing attempts. |
| cleanupRatio | Fixed-variable threshold that triggers variable cleanup.|

---

## Cuts Generation

Parameters related to cut generation.

| Parameter | Description |
|------------|------------|
| enabled | Enables cut generation |

---

## Numerical

General numerical constants.

| Parameter | Description |
|------------|------------|
| plusInfinity | Positive sentinel value |
| minusInfinity | Negative sentinel value |
| epsilon | Numerical comparison tolerance |


## MILP

Parameters related to solve residual MILP.

| Parameter | Description |
|------------|------------|
| enabled | Enables the residual MILP solver. |
| maxVariables | Maximum number of variables not fixed to zero, active or priced out, allowed to trigger MILP solving. |
| maxConstraints | Maximum number of constraints in the MILP. Cuts only take the room left by the others. |
| timeLimit | Time limit of each MILP call, in seconds. |
| includeCuts | Adds the cuts of the node to the MILP. |
| callStrategy | When a node calls the MILP, always within the two size limits. `NODE_END`: at the end of a node that did not prove optimality. `WITHIN_LIMITS`: as soon as the node fits the limits, even before its first iteration. In both, each node tries the MILP once; if it does not solve the node, the relaxation goes on with the iterations left. |
| solver | MILP solver backend to use. Currently only GUROBI is supported.|

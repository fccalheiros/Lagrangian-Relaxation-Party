# Configuration Parameters

## lagrangian

Parameters related to the Lagrangian relaxation procedure.

| Parameter | Description |
|------------|------------|
| maxIterations | Maximum number of subgradient iterations |
| initialAlpha | Initial alpha parameter |
| changeAlphaIterations | Iterations before alpha update |
| stopGap | Gap used as stopping criterion |
| lambda | Subgradient lambda parameter |

### restart

| Parameter | Description |
|------------|------------|
| enabled | Enables periodic restart |
| iterations | Restart frequency |

---

## columnGeneration

Parameters related to column generation and pricing.

| Parameter | Description |
|------------|------------|
| startIteration | First iteration where pricing is allowed |
| priceOutRatio | Price-out ratio |
| priceOutCutoff | Reduced cost cutoff used in pricing |

---

## branchAndBound

Parameters related to tree exploration.

| Parameter | Description |
|------------|------------|
| searchAlgorithm | DFS, BFS, BEST_BOUND, CUSTOM or NONE |
| variableSelection | HIGH_INCUMBENT_COST or LOW_LAGRANGIAN |
| maxDepth | Maximum tree depth |
| maxNodes | Maximum number of explored nodes |
| threads | Number of worker threads |

---

## fixing

Parameters related to variable fixing heuristics.

| Parameter | Description |
|------------|------------|
| ratio | Initial fixing ratio |
| step | Ratio increment |
| max | Maximum fixing ratio |
| cleanFactor | Numerical threshold used during fixing |

---

## cuts

Parameters related to cut generation.

| Parameter | Description |
|------------|------------|
| enabled | Enables cut generation |

---

## numerical

General numerical constants.

| Parameter | Description |
|------------|------------|
| plusInfinity | Positive sentinel value |
| minusInfinity | Negative sentinel value |
| epsilon | Numerical comparison tolerance |
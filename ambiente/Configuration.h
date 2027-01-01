#pragma once

#ifndef _CONFIGURATION_H
#define _CONFIGURATION_H

#include <string>
#include <vector>

enum class SearchAlgorithm
{
    DFS,
    BFS,
    BEST_BOUND,
    CUSTOM,
    NONE
};

enum class VariableSelection
{
    HIGH_INCUMBENT_COST,
    LOW_LAGRANGIAN
};

enum class RelaxationSolver
{
    RGP,
    GENERIC
};

enum class PriceOutStrategy
{
    ABSOLUTE_COST,
    COST_PER_CONSTRAINT
};

// When a node calls the residual MILP; the size limits apply to every strategy.
enum class MILPCallStrategy
{
    NODE_END,       // at the end of a node that did not prove optimality
    WITHIN_LIMITS   // as soon as the node fits the size limits
};

enum class MILPSolverType
{
    GUROBI,
    CBC,
    SCIP,
    CPLEX,
    NONE
};

std::string SearchAlgorithmToString(SearchAlgorithm value);
std::string VariableSelectionToString(VariableSelection value);
std::string MILPSolverToString(MILPSolverType value);
std::string MILPCallStrategyToString(MILPCallStrategy value);
std::string RelaxationSolverToString(RelaxationSolver value);
std::string PriceOutStrategyToString(PriceOutStrategy value);

// What depends on the formulation of the problem being solved.
struct ProblemConfig
{
    int optimalityGap = 1;   // bounds closer than this prove the optimum
};

struct RestartConfig
{
    bool enabled = false;
    int iterations = 1001;
};

struct LagrangianConfig
{
    RelaxationSolver solver = RelaxationSolver::RGP;
    int maxIterations = 10000;
    int initialAlpha = 2;
    int changeAlphaIterations = 400;
    double lambda = 0.5;
    RestartConfig restart;
};

struct ColumnGenerationConfig
{
    int pricingFrequency = 10001;
    PriceOutStrategy priceOutStrategy = PriceOutStrategy::ABSOLUTE_COST;
    double priceOutCutoff = 1073610756.0;
    double priceInMarginRatio = 0.0;
    bool keepPricedOutInChildren = false;
};

struct BranchAndBoundConfig
{
    SearchAlgorithm searchAlgorithm = SearchAlgorithm::BFS;
    VariableSelection variableSelection = VariableSelection::HIGH_INCUMBENT_COST;

    int maxDepth = 10;
    int maxNodes = 500;
    int threads = 0;
};

struct FixingConfig
{
    double activationGapRatio = 0.9;
    double fixingStep = 0.05;
    double maxFixingRatio = 0.5;
    double cleanupRatio = 0.0000001;
};

struct CutConfig
{
    bool enabled = true;
};

struct NumericalConfig
{
    double plusInfinity = 1073610756.0;
    double minusInfinity = -1073610755.0;
	double epsilon = 1e-6;
};

struct MILPConfig
{
    bool enabled = false;
	int maxVariables = 2000;
	int maxConstraints = 2000;
	double timeLimit = 60.0;   // seconds per call
	bool includeCuts = false;
	MILPCallStrategy callStrategy = MILPCallStrategy::NODE_END;
	MILPSolverType solver = MILPSolverType::GUROBI;
};

class Configuration
{
public:

    ProblemConfig problem;
    LagrangianConfig lagrangian;
    ColumnGenerationConfig columnGeneration;
    BranchAndBoundConfig branchAndBound;
    FixingConfig fixing;
    CutConfig cuts;
    NumericalConfig numerical;
	MILPConfig milp;

public:

    Configuration() = default;

    // Overrides are "section.key=value" assignments applied over the file before it is parsed.
    bool Load(const std::string& fileName, const std::vector<std::string>& overrides = {});

    // The effective configuration, in the layout of the configuration file, on a single line.
    std::string ToJson() const;
};

#endif

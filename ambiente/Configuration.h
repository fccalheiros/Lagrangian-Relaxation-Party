#pragma once

#ifndef _CONFIGURATION_H
#define _CONFIGURATION_H

#include <string>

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

std::string SearchAlgorithmToString(SearchAlgorithm value);
std::string VariableSelectionToString(VariableSelection value);

struct RestartConfig
{
    bool enabled = false;
    int iterations = 1001;
};

struct LagrangianConfig
{
    int maxIterations = 10000;
    int initialAlpha = 2;
    int changeAlphaIterations = 400;
    int stopGap = 1;

    double lambda = 0.5;

    RestartConfig restart;
};

struct ColumnGenerationConfig
{
    int startIteration = 10001;

    double priceOutRatio = 0.0;
    double priceOutCutoff = 1073610756.0;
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
    double ratio = 0.9;
    double step = 0.05;
    double max = 0.5;

    double cleanFactor = 0.0000001;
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

class Configuration
{
public:

    LagrangianConfig lagrangian;
    ColumnGenerationConfig columnGeneration;
    BranchAndBoundConfig branchAndBound;
    FixingConfig fixing;
    CutConfig cuts;
    NumericalConfig numerical;

public:

    Configuration() = default;

    bool Load(const std::string& fileName);

    std::string Print() const;
};

#endif

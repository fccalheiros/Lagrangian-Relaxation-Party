#include "Configuration.h"
#include "external/json.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

using json = nlohmann::json;

static std::string NormalizeToken(std::string value)
{
    value.erase(std::remove(value.begin(), value.end(), '_'), value.end());
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });

    return value;
}

static SearchAlgorithm ParseSearchAlgorithm(const std::string& value)
{
    const std::string normalized = NormalizeToken(value);

    if (normalized == "DFS") return SearchAlgorithm::DFS;
    if (normalized == "BESTBOUND") return SearchAlgorithm::BEST_BOUND;
    if (normalized == "CUSTOM") return SearchAlgorithm::CUSTOM;
    if (normalized == "NONE") return SearchAlgorithm::NONE;

    return SearchAlgorithm::BFS;
}

static VariableSelection ParseVariableSelection(const std::string& value)
{
    const std::string normalized = NormalizeToken(value);

    if (normalized == "LOWLAGRANGIAN") return VariableSelection::LOW_LAGRANGIAN;
    if (normalized == "LOWLAGRANGEAN") return VariableSelection::LOW_LAGRANGIAN;
    if (normalized == "HIGHINCUMBENTCOST") return VariableSelection::HIGH_INCUMBENT_COST;

    return VariableSelection::HIGH_INCUMBENT_COST;
}

std::string SearchAlgorithmToString(SearchAlgorithm value)
{
    switch (value)
    {
    case SearchAlgorithm::DFS: return "DFS";
    case SearchAlgorithm::BFS: return "BFS";
    case SearchAlgorithm::BEST_BOUND: return "BEST_BOUND";
    case SearchAlgorithm::CUSTOM: return "CUSTOM";
    case SearchAlgorithm::NONE: return "NONE";
    }

    return "NONE";
}

std::string VariableSelectionToString(VariableSelection value)
{
    switch (value)
    {
    case VariableSelection::HIGH_INCUMBENT_COST: return "HIGH_INCUMBENT_COST";
    case VariableSelection::LOW_LAGRANGIAN: return "LOW_LAGRANGIAN";
    }

    return "HIGH_INCUMBENT_COST";
}

bool Configuration::Load(const std::string& fileName)
{
    std::ifstream file(fileName);

    if (!file.is_open())
        return false;

    try
    {
        json j;
        file >> j;

        if (j.contains("lagrangian"))
        {
            const json& lag = j["lagrangian"];

            lagrangian.maxIterations = lag.value("maxIterations", lagrangian.maxIterations);
            lagrangian.initialAlpha = lag.value("initialAlpha", lagrangian.initialAlpha);
            lagrangian.changeAlphaIterations = lag.value("changeAlphaIterations", lagrangian.changeAlphaIterations);
            lagrangian.stopGap = lag.value("stopGap", lagrangian.stopGap);
            lagrangian.lambda = lag.value("lambda", lagrangian.lambda);

            if (lag.contains("restart"))
            {
                const json& restart = lag["restart"];

                lagrangian.restart.enabled = restart.value("enabled", lagrangian.restart.enabled);
                lagrangian.restart.iterations = restart.value("iterations", lagrangian.restart.iterations);
            }
        }

        if (j.contains("columnGeneration"))
        {
            const json& cg = j["columnGeneration"];

            columnGeneration.startIteration = cg.value("startIteration", columnGeneration.startIteration);
            columnGeneration.priceOutRatio = cg.value("priceOutRatio", columnGeneration.priceOutRatio);
            columnGeneration.priceOutCutoff = cg.value("priceOutCutoff", columnGeneration.priceOutCutoff);
        }

        if (j.contains("branchAndBound"))
        {
            const json& bb = j["branchAndBound"];

            branchAndBound.maxDepth = bb.value("maxDepth", branchAndBound.maxDepth);
            branchAndBound.maxNodes = bb.value("maxNodes", branchAndBound.maxNodes);
            branchAndBound.threads = bb.value("threads", branchAndBound.threads);

            branchAndBound.searchAlgorithm =
                ParseSearchAlgorithm(bb.value("searchAlgorithm", "BFS"));

            branchAndBound.variableSelection =
                ParseVariableSelection(bb.value("variableSelection", "HIGH_INCUMBENT_COST"));
        }

        if (j.contains("fixing"))
        {
            const json& fix = j["fixing"];

            fixing.ratio = fix.value("ratio", fixing.ratio);
            fixing.step = fix.value("step", fixing.step);
            fixing.max = fix.value("max", fixing.max);
            fixing.cleanFactor = fix.value("cleanFactor", fixing.cleanFactor);
        }

        if (j.contains("cuts"))
        {
            cuts.enabled = j["cuts"].value("enabled", cuts.enabled);
        }

        if (j.contains("numerical"))
        {
            const json& num = j["numerical"];

            numerical.plusInfinity = num.value("plusInfinity", numerical.plusInfinity);
            numerical.minusInfinity = num.value("minusInfinity", numerical.minusInfinity);
			numerical.epsilon = num.value("epsilon", numerical.epsilon);
        }
    }
    catch (...)
    {
        return false;
    }

    return true;
}

std::string Configuration::Print() const
{
    std::stringstream ss;

    ss << "------------------------------------------------------\n";
    ss << "Parameters\n";
    ss << "------------------------------------------------------\n";

    ss << "\n    [lagrangian]\n";
    ss << "        maxIterations=" << lagrangian.maxIterations << "\n";
    ss << "        initialAlpha=" << lagrangian.initialAlpha << "\n";
    ss << "        changeAlphaIterations=" << lagrangian.changeAlphaIterations << "\n";
    ss << "        stopGap=" << lagrangian.stopGap << "\n";
    ss << "        lambda=" << lagrangian.lambda << "\n";
    ss << "        restart.enabled=" << lagrangian.restart.enabled << "\n";
    ss << "        restart.iterations=" << lagrangian.restart.iterations << "\n";

    ss << "\n    [columnGeneration]\n";
    ss << "        startIteration=" << columnGeneration.startIteration << "\n";
    ss << "        priceOutRatio=" << columnGeneration.priceOutRatio << "\n";
    ss << "        priceOutCutoff=" << columnGeneration.priceOutCutoff << "\n";

    ss << "\n    [branchAndBound]\n";
    ss << "        searchAlgorithm=" << SearchAlgorithmToString(branchAndBound.searchAlgorithm) << "\n";
    ss << "        variableSelection=" << VariableSelectionToString(branchAndBound.variableSelection) << "\n";
    ss << "        maxDepth=" << branchAndBound.maxDepth << "\n";
    ss << "        maxNodes=" << branchAndBound.maxNodes << "\n";
    ss << "        threads=" << branchAndBound.threads << "\n";

    ss << "\n    [fixing]\n";
    ss << "        ratio=" << fixing.ratio << "\n";
    ss << "        step=" << fixing.step << "\n";
    ss << "        max=" << fixing.max << "\n";
    ss << "        cleanFactor=" << fixing.cleanFactor << "\n";

    ss << "\n    [cuts]\n";
    ss << "        enabled=" << cuts.enabled << "\n";

    ss << "\n    [numerical]\n";
    ss << "        plusInfinity=" << numerical.plusInfinity << "\n";
    ss << "        minusInfinity=" << numerical.minusInfinity << "\n";
	ss << "        epsilon=" << numerical.epsilon << "\n";

    ss << "------------------------------------------------------\n";

    return ss.str();
}

#include "Configuration.h"
#include "external/json.hpp"

#include <algorithm>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <iostream>

using json = nlohmann::json;

static bool HasOnlyKeys(const json& object, std::initializer_list<const char*> allowedKeys)
{
    if (!object.is_object())
        return false;

    for (auto it = object.begin(); it != object.end(); ++it)
    {
        const std::string& key = it.key();
        if (std::find(allowedKeys.begin(), allowedKeys.end(), key) == allowedKeys.end())
            return false;
    }

    return true;
}

// Applies "section.key=value" to j. The value is read as JSON (number, boolean, quoted string), or else as a plain string.
static bool ApplyOverride(json& j, const std::string& assignment)
{
    size_t equals = assignment.find('=');
    if (equals == std::string::npos || equals == 0) {
        std::cout << "Invalid override (expected key=value): " << assignment << std::endl;
        return false;
    }

    std::string pointer = "/" + assignment.substr(0, equals);
    std::replace(pointer.begin(), pointer.end(), '.', '/');
    std::string text = assignment.substr(equals + 1);

    json value = json::parse(text, nullptr, false);
    if (value.is_discarded())
        value = text;

    j[json::json_pointer(pointer)] = value;
    return true;
}

static bool TryParseSearchAlgorithm(const std::string& value, SearchAlgorithm& parsed)
{
    if (value == "DFS") { parsed = SearchAlgorithm::DFS; return true; }
    if (value == "BFS") { parsed = SearchAlgorithm::BFS; return true; }
    if (value == "BEST_BOUND") { parsed = SearchAlgorithm::BEST_BOUND; return true; }
    if (value == "CUSTOM") { parsed = SearchAlgorithm::CUSTOM; return true; }
    if (value == "NONE") { parsed = SearchAlgorithm::NONE; return true; }

    return false;
}

static bool TryParseVariableSelection(const std::string& value, VariableSelection& parsed)
{
    if (value == "HIGH_INCUMBENT_COST") { parsed = VariableSelection::HIGH_INCUMBENT_COST; return true; }
    if (value == "LOW_LAGRANGIAN") { parsed = VariableSelection::LOW_LAGRANGIAN; return true; }

    return false;
}

static bool TryParseRelaxationSolver(const std::string& value, RelaxationSolver& parsed)
{
    if (value == "RGP") { parsed = RelaxationSolver::RGP; return true; }
    if (value == "GENERIC") { parsed = RelaxationSolver::GENERIC; return true; }
    return false;
}

static bool TryParsePriceOutStrategy(const std::string& value, PriceOutStrategy& parsed)
{
    if (value == "ABSOLUTE_COST") { parsed = PriceOutStrategy::ABSOLUTE_COST; return true; }
    if (value == "COST_PER_CONSTRAINT") { parsed = PriceOutStrategy::COST_PER_CONSTRAINT; return true; }
    return false;
}

static bool TryParseMILPSolver(const std::string& value, MILPSolver& parsed)
{
    if (value == "GUROBI") { parsed = MILPSolver::GUROBI; return true; }
    if (value == "CBC") { parsed = MILPSolver::CBC; return true; }
    if (value == "SCIP") { parsed = MILPSolver::SCIP; return true; }
    if (value == "CPLEX") { parsed = MILPSolver::CPLEX; return true; }
    if (value == "NONE") { parsed = MILPSolver::NONE; return true; }
    return false;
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

std::string RelaxationSolverToString(RelaxationSolver value)
{
    switch (value)
    {
    case RelaxationSolver::RGP: return "RGP";
    case RelaxationSolver::GENERIC: return "GENERIC";
    }
    return "RGP";
}

std::string PriceOutStrategyToString(PriceOutStrategy value)
{
    switch (value)
    {
    case PriceOutStrategy::ABSOLUTE_COST: return "ABSOLUTE_COST";
    case PriceOutStrategy::COST_PER_CONSTRAINT: return "COST_PER_CONSTRAINT";
    }
    return "ABSOLUTE_COST";
}

std::string MILPSolverToString(MILPSolver value)
{
    switch (value)
    {
    case MILPSolver::GUROBI: return "GUROBI";
    case MILPSolver::CBC: return "CBC";
    case MILPSolver::SCIP: return "SCIP";
    case MILPSolver::CPLEX: return "CPLEX";
    }
    return "NONE";
}

bool Configuration::Load(const std::string& fileName, const std::vector<std::string>& overrides)
{
    std::ifstream file(fileName);

    if (!file.is_open()) {
        return false;
    }

    try
    {
        json j;
        file >> j;

        for (const std::string& assignment : overrides) {
            if (!ApplyOverride(j, assignment))
                return false;
        }

        if (!HasOnlyKeys(j, { "lagrangian", "columnGeneration", "branchAndBound", "fixing", "cuts", "numerical", "milp" }))
            return false;

        if (j.contains("lagrangian"))
        {
            const json& lag = j["lagrangian"];
            if (!HasOnlyKeys(lag, { "solver", "maxIterations", "initialAlpha", "changeAlphaIterations", "stopGap", "lambda", "restart" }))
                return false;

            if (lag.contains("solver") &&
                !TryParseRelaxationSolver(lag.value("solver", ""), lagrangian.solver))
                return false;

            lagrangian.maxIterations = lag.value("maxIterations", lagrangian.maxIterations);
            lagrangian.initialAlpha = lag.value("initialAlpha", lagrangian.initialAlpha);
            lagrangian.changeAlphaIterations = lag.value("changeAlphaIterations", lagrangian.changeAlphaIterations);
            lagrangian.stopGap = lag.value("stopGap", lagrangian.stopGap);
            lagrangian.lambda = lag.value("lambda", lagrangian.lambda);

            if (lag.contains("restart"))
            {
                const json& restart = lag["restart"];
                if (!HasOnlyKeys(restart, { "enabled", "iterations" }))
                    return false;

                lagrangian.restart.enabled = restart.value("enabled", lagrangian.restart.enabled);
                lagrangian.restart.iterations = restart.value("iterations", lagrangian.restart.iterations);
            }
        }

        if (j.contains("columnGeneration"))
        {
            const json& cg = j["columnGeneration"];
            if (!HasOnlyKeys(cg, { "pricingFrequency", "priceOutRatio", "priceOutStrategy", "priceOutCutoff", "priceInMarginRatio", "keepPricedOutInChildren" }))
                return false;

            columnGeneration.pricingFrequency = cg.value("pricingFrequency", columnGeneration.pricingFrequency);
            columnGeneration.priceOutRatio = cg.value("priceOutRatio", columnGeneration.priceOutRatio);
            columnGeneration.priceOutCutoff = cg.value("priceOutCutoff", columnGeneration.priceOutCutoff);
            columnGeneration.priceInMarginRatio = cg.value("priceInMarginRatio", columnGeneration.priceInMarginRatio);
            columnGeneration.keepPricedOutInChildren = cg.value("keepPricedOutInChildren", columnGeneration.keepPricedOutInChildren);

            if (cg.contains("priceOutStrategy") &&
                !TryParsePriceOutStrategy(cg.value("priceOutStrategy", ""), columnGeneration.priceOutStrategy))
                return false;
        }

        if (j.contains("branchAndBound"))
        {
            const json& bb = j["branchAndBound"];
            if (!HasOnlyKeys(bb, { "searchAlgorithm", "variableSelection", "maxDepth", "maxNodes", "threads" }))
                return false;

            branchAndBound.maxDepth = bb.value("maxDepth", branchAndBound.maxDepth);
            branchAndBound.maxNodes = bb.value("maxNodes", branchAndBound.maxNodes);
            branchAndBound.threads = bb.value("threads", branchAndBound.threads);

            if (bb.contains("searchAlgorithm") &&
                !TryParseSearchAlgorithm(bb.value("searchAlgorithm", ""), branchAndBound.searchAlgorithm))
                return false;

            if (bb.contains("variableSelection") &&
                !TryParseVariableSelection(bb.value("variableSelection", ""), branchAndBound.variableSelection))
                return false;
        }

        if (j.contains("fixing"))
        {
            const json& fix = j["fixing"];
            if (!HasOnlyKeys(fix, { "activationGapRatio", "fixingStep", "maxFixingRatio", "cleanupRatio" }))
                return false;

            fixing.activationGapRatio = fix.value("activationGapRatio", fixing.activationGapRatio);
            fixing.fixingStep = fix.value("fixingStep", fixing.fixingStep);
            fixing.maxFixingRatio = fix.value("maxFixingRatio", fixing.maxFixingRatio);
            fixing.cleanupRatio = fix.value("cleanupRatio", fixing.cleanupRatio);
        }

        if (j.contains("cuts"))
        {
            if (!HasOnlyKeys(j["cuts"], { "enabled" }))
                return false;

            cuts.enabled = j["cuts"].value("enabled", cuts.enabled);
        }

        if (j.contains("numerical"))
        {
            const json& num = j["numerical"];
            if (!HasOnlyKeys(num, { "plusInfinity", "minusInfinity", "epsilon" }))
                return false;

            numerical.plusInfinity = num.value("plusInfinity", numerical.plusInfinity);
            numerical.minusInfinity = num.value("minusInfinity", numerical.minusInfinity);
			numerical.epsilon = num.value("epsilon", numerical.epsilon);
        }

        if (j.contains("milp"))
        {
            const json& lp = j["milp"];
            if (!HasOnlyKeys(lp, { "enabled", "maxVariables", "solver" }))
                return false;

            //lagrangian.restart.enabled = restart.value("enabled", lagrangian.restart.enabled);
            milp.enabled = lp.value("enabled", milp.enabled);
            milp.maxVariables = lp.value("maxVariables", milp.maxVariables);
            if (lp.contains("solver") && 
                !TryParseMILPSolver(lp.value("solver", ""), milp.solver))
                return false;
			}
    }
    catch (const std::exception& ex)
    {
        std::cout << "Configuration parse error: "
            << ex.what()
            << std::endl;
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
    ss << "        solver=" << RelaxationSolverToString(lagrangian.solver) << "\n";
    ss << "        maxIterations=" << lagrangian.maxIterations << "\n";
    ss << "        initialAlpha=" << lagrangian.initialAlpha << "\n";
    ss << "        changeAlphaIterations=" << lagrangian.changeAlphaIterations << "\n";
    ss << "        stopGap=" << lagrangian.stopGap << "\n";
    ss << "        lambda=" << lagrangian.lambda << "\n";
    ss << "        restart.enabled=" << lagrangian.restart.enabled << "\n";
    ss << "        restart.iterations=" << lagrangian.restart.iterations << "\n";

    ss << "\n    [columnGeneration]\n";
    ss << "        pricingFrequency=" << columnGeneration.pricingFrequency << "\n";
    ss << "        priceOutRatio=" << columnGeneration.priceOutRatio << "\n";
    ss << "        priceOutStrategy=" << PriceOutStrategyToString(columnGeneration.priceOutStrategy) << "\n";
    ss << "        priceOutCutoff=" << columnGeneration.priceOutCutoff << "\n";
    ss << "        priceInMarginRatio=" << columnGeneration.priceInMarginRatio << "\n";
    ss << "        keepPricedOutInChildren=" << columnGeneration.keepPricedOutInChildren << "\n";

    ss << "\n    [branchAndBound]\n";
    ss << "        searchAlgorithm=" << SearchAlgorithmToString(branchAndBound.searchAlgorithm) << "\n";
    ss << "        variableSelection=" << VariableSelectionToString(branchAndBound.variableSelection) << "\n";
    ss << "        maxDepth=" << branchAndBound.maxDepth << "\n";
    ss << "        maxNodes=" << branchAndBound.maxNodes << "\n";
    ss << "        threads=" << branchAndBound.threads << "\n";

    ss << "\n    [fixing]\n";
    ss << "        activationGapRatio=" << fixing.activationGapRatio << "\n";
    ss << "        fixingStep=" << fixing.fixingStep << "\n";
    ss << "        maxFixingRatio=" << fixing.maxFixingRatio << "\n";
    ss << "        cleanupRatio=" << fixing.cleanupRatio << "\n";

    ss << "\n    [cuts]\n";
    ss << "        enabled=" << cuts.enabled << "\n";

    ss << "\n    [numerical]\n";
    ss << "        plusInfinity=" << numerical.plusInfinity << "\n";
    ss << "        minusInfinity=" << numerical.minusInfinity << "\n";
	ss << "        epsilon=" << numerical.epsilon << "\n";

    ss << "\n    [milp]\n";
    ss << "        enabled=" << milp.enabled << "\n";
    ss << "        maxVariables=" << milp.maxVariables << "\n";
    ss << "        solver = " << MILPSolverToString(milp.solver) << "\n";

    ss << "------------------------------------------------------\n";

    return ss.str();
}

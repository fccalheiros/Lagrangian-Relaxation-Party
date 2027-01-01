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

static bool TryParseMILPCallStrategy(const std::string& value, MILPCallStrategy& parsed)
{
    if (value == "NODE_END") { parsed = MILPCallStrategy::NODE_END; return true; }
    if (value == "WITHIN_LIMITS") { parsed = MILPCallStrategy::WITHIN_LIMITS; return true; }
    return false;
}

static bool TryParseMILPSolver(const std::string& value, MILPSolverType& parsed)
{
    if (value == "GUROBI") { parsed = MILPSolverType::GUROBI; return true; }
    if (value == "CBC") { parsed = MILPSolverType::CBC; return true; }
    if (value == "SCIP") { parsed = MILPSolverType::SCIP; return true; }
    if (value == "CPLEX") { parsed = MILPSolverType::CPLEX; return true; }
    if (value == "NONE") { parsed = MILPSolverType::NONE; return true; }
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

std::string MILPCallStrategyToString(MILPCallStrategy value)
{
    switch (value)
    {
    case MILPCallStrategy::NODE_END: return "NODE_END";
    case MILPCallStrategy::WITHIN_LIMITS: return "WITHIN_LIMITS";
    }
    return "NODE_END";
}

std::string MILPSolverToString(MILPSolverType value)
{
    switch (value)
    {
    case MILPSolverType::GUROBI: return "GUROBI";
    case MILPSolverType::CBC: return "CBC";
    case MILPSolverType::SCIP: return "SCIP";
    case MILPSolverType::CPLEX: return "CPLEX";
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

        if (!HasOnlyKeys(j, { "problem", "lagrangian", "columnGeneration", "branchAndBound", "fixing", "cuts", "numerical", "milp" }))
            return false;

        if (j.contains("problem"))
        {
            const json& prob = j["problem"];
            if (!HasOnlyKeys(prob, { "optimalityGap" }))
                return false;

            problem.optimalityGap = prob.value("optimalityGap", problem.optimalityGap);
        }

        if (j.contains("lagrangian"))
        {
            const json& lag = j["lagrangian"];
            if (!HasOnlyKeys(lag, { "solver", "maxIterations", "initialAlpha", "changeAlphaIterations", "lambda", "restart" }))
                return false;

            if (lag.contains("solver") &&
                !TryParseRelaxationSolver(lag.value("solver", ""), lagrangian.solver))
                return false;

            lagrangian.maxIterations = lag.value("maxIterations", lagrangian.maxIterations);
            lagrangian.initialAlpha = lag.value("initialAlpha", lagrangian.initialAlpha);
            lagrangian.changeAlphaIterations = lag.value("changeAlphaIterations", lagrangian.changeAlphaIterations);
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
            if (!HasOnlyKeys(cg, { "pricingFrequency", "priceOutStrategy", "priceOutCutoff", "priceInMarginRatio", "keepPricedOutInChildren" }))
                return false;

            columnGeneration.pricingFrequency = cg.value("pricingFrequency", columnGeneration.pricingFrequency);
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
            if (!HasOnlyKeys(lp, { "enabled", "maxVariables", "maxConstraints", "timeLimit", "includeCuts", "callStrategy", "solver" }))
                return false;

            //lagrangian.restart.enabled = restart.value("enabled", lagrangian.restart.enabled);
            milp.enabled = lp.value("enabled", milp.enabled);
            milp.maxVariables = lp.value("maxVariables", milp.maxVariables);
            milp.maxConstraints = lp.value("maxConstraints", milp.maxConstraints);
            milp.timeLimit = lp.value("timeLimit", milp.timeLimit);
            milp.includeCuts = lp.value("includeCuts", milp.includeCuts);
            if (lp.contains("callStrategy") &&
                !TryParseMILPCallStrategy(lp.value("callStrategy", ""), milp.callStrategy))
                return false;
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

std::string Configuration::ToJson() const
{
    nlohmann::ordered_json j;

    j["problem"]["optimalityGap"] = problem.optimalityGap;
    j["lagrangian"]["solver"] = RelaxationSolverToString(lagrangian.solver);
    j["lagrangian"]["maxIterations"] = lagrangian.maxIterations;
    j["lagrangian"]["initialAlpha"] = lagrangian.initialAlpha;
    j["lagrangian"]["changeAlphaIterations"] = lagrangian.changeAlphaIterations;
    j["lagrangian"]["lambda"] = lagrangian.lambda;
    j["lagrangian"]["restart"]["enabled"] = lagrangian.restart.enabled;
    j["lagrangian"]["restart"]["iterations"] = lagrangian.restart.iterations;

    j["columnGeneration"]["pricingFrequency"] = columnGeneration.pricingFrequency;
    j["columnGeneration"]["priceOutStrategy"] = PriceOutStrategyToString(columnGeneration.priceOutStrategy);
    j["columnGeneration"]["priceOutCutoff"] = columnGeneration.priceOutCutoff;
    j["columnGeneration"]["priceInMarginRatio"] = columnGeneration.priceInMarginRatio;
    j["columnGeneration"]["keepPricedOutInChildren"] = columnGeneration.keepPricedOutInChildren;

    j["branchAndBound"]["searchAlgorithm"] = SearchAlgorithmToString(branchAndBound.searchAlgorithm);
    j["branchAndBound"]["variableSelection"] = VariableSelectionToString(branchAndBound.variableSelection);
    j["branchAndBound"]["maxDepth"] = branchAndBound.maxDepth;
    j["branchAndBound"]["maxNodes"] = branchAndBound.maxNodes;
    j["branchAndBound"]["threads"] = branchAndBound.threads;

    j["fixing"]["activationGapRatio"] = fixing.activationGapRatio;
    j["fixing"]["fixingStep"] = fixing.fixingStep;
    j["fixing"]["maxFixingRatio"] = fixing.maxFixingRatio;
    j["fixing"]["cleanupRatio"] = fixing.cleanupRatio;

    j["cuts"]["enabled"] = cuts.enabled;

    j["numerical"]["plusInfinity"] = numerical.plusInfinity;
    j["numerical"]["minusInfinity"] = numerical.minusInfinity;
    j["numerical"]["epsilon"] = numerical.epsilon;

    j["milp"]["enabled"] = milp.enabled;
    j["milp"]["maxVariables"] = milp.maxVariables;
    j["milp"]["maxConstraints"] = milp.maxConstraints;
    j["milp"]["timeLimit"] = milp.timeLimit;
    j["milp"]["includeCuts"] = milp.includeCuts;
    j["milp"]["callStrategy"] = MILPCallStrategyToString(milp.callStrategy);
    j["milp"]["solver"] = MILPSolverToString(milp.solver);

    return j.dump();
}

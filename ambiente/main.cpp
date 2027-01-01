#include "main.h"

#include "Configuration.h"
#include "RGPManager.h"
#include "LagrangianRelaxation.h"
#include "RGPLagrangianRelaxation.h"
#include "MILP/MILPSolver.h"

#include <fstream>
#include <iomanip>
#include <cctype>

// Major 1: master's thesis; 2: branch and bound; 3: current work. Raised by hand before each commit.
static const char* VERSION = "3.4.7";

Timer globalTimer;

int originalMain (int argc, char * argv[]) {

    CommandLineOptions options;
    int exitCode;
    if (!ReadCommandLine(argc, argv, options, exitCode))
        return exitCode;

    srand(13);

    std::string configWarning;
    Configuration* config = LoadConfig(options.configFile, options.overrides, configWarning);
    DisableUnavailableMILP(config->milp);
    Solver* solver;
    if (config->lagrangian.solver == RelaxationSolver::GENERIC)
        solver = new LagrangianRelaxation(config);
    else
        solver = new RGPLagrangianRelaxation(config);
    auto sorter = std::make_shared<ParallelSorter>();
    RGPManager *manager = new RGPManager(config, sorter);
    manager->GenerateProblem(&options.instanceFile[0]);
    FillDefaultFileNames(options, manager, config);

    // Declared before the tree: the node managers hand their last records to it when they are destroyed.
    std::unique_ptr<TraceWriter> trace;
    BBTree bbTree(manager, solver, config);

    if (!options.lpFile.empty()) {
        std::ofstream file(options.lpFile);
        file << manager->PrintLP();
    }
    else {
        trace = std::make_unique<TraceWriter>(options.traceFile);
        trace->SetWatchList(options.watchList);
        StartTrace(*trace, config, configWarning, manager);
        globalTimer.Reset();
        bbTree.GO();
        FinishTrace(*trace, bbTree, manager);
        AccumulatedScopedTimer::PrintReport();
        bbTree.Print(options.treeFile, manager->DefaultFilePrefix());
        manager->PrintSolution(options.solutionFile, bbTree.getUpperBound(), bbTree.IsOptimal());
    }

    delete manager;
    delete config;
    delete solver;
    return 0;
}

// Parses argv and handles --help and --version. False means the program must end with exitCode.
static bool ReadCommandLine(int argc, char* argv[], CommandLineOptions& options, int& exitCode)
{
    exitCode = 0;
    if (!ParseCommandLine(argc, argv, options)) {
        PrintUsage(argv[0]);
        exitCode = 1;
        return false;
    }
    if (options.help) {
        PrintUsage(argv[0]);
        return false;
    }
    if (options.version) {
        std::cout << VERSION << std::endl;
        return false;
    }
    std::cout << "Version: " << VERSION << std::endl;
    return true;
}

// Default names carry instance and search, so runs sharing a folder do not collide.
static void FillDefaultFileNames(CommandLineOptions& options, RGPManager* manager, const Configuration* config)
{
    std::string prefix = manager->DefaultFilePrefix() + "." + SearchAlgorithmToString(config->branchAndBound.searchAlgorithm);
    if (options.treeFile.empty())     options.treeFile = prefix + ".tree.json";
    if (options.solutionFile.empty()) options.solutionFile = prefix + ".sol.json";
    if (options.traceFile.empty())    options.traceFile = prefix + ".trace.jsonl";
}

// Run-level records before the branch and bound; the root manager then writes the records it buffered.
static void StartTrace(TraceWriter& trace, const Configuration* config, const std::string& configWarning, RGPManager* manager)
{
    trace.Version(VERSION);
    trace.Config(config->ToJson());
    if (!configWarning.empty())
        trace.Warning(configWarning);
    manager->GetTrace().Attach(&trace, 0);
}

// Run-level records after the branch and bound.
static void FinishTrace(TraceWriter& trace, BBTree& bbTree, RGPManager* manager)
{
    bool optimal = bbTree.IsOptimal();
    trace.BranchAndBoundEnd(bbTree.NodesExecuted(), optimal, bbTree.getUpperBound(), bbTree.evaluateLowerBound(0),
        globalTimer.ElapsedSeconds(), globalTimer.CpuElapsedSeconds());
    trace.BestSolution(manager->SolutionJson(bbTree.getUpperBound(), optimal, false));
    trace.Tree(bbTree.TreeJson(manager->DefaultFilePrefix(), false));
    trace.Profiling(AccumulatedScopedTimer::ReportJson());
}

// Fills options from argv; false when an option is unknown or lacks its value, or the two files are missing.
static bool ParseCommandLine(int argc, char* argv[], CommandLineOptions& options)
{
    std::vector<std::string> positional;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--help")         options.help = true;
        else if (arg == "--version") options.version = true;
        else if (arg == "--sol")  { if (!ReadOptionValue(argc, argv, i, options.solutionFile)) return false; }
        else if (arg == "--tree") { if (!ReadOptionValue(argc, argv, i, options.treeFile)) return false; }
        else if (arg == "--trace") { if (!ReadOptionValue(argc, argv, i, options.traceFile)) return false; }
        else if (arg == "--lp")   { if (!ReadOptionValue(argc, argv, i, options.lpFile)) return false; }
        else if (arg == "--watch") {
            std::string list;
            if (!ReadOptionValue(argc, argv, i, list) || !ParseVariableList(list, options.watchList)) return false;
        }
        else if (arg == "--set") {
            std::string assignment;
            if (!ReadOptionValue(argc, argv, i, assignment)) return false;
            options.overrides.push_back(assignment);
        }
        else if (arg.rfind("--", 0) == 0) {
            std::cout << "Unknown option: " << arg << std::endl;
            return false;
        }
        else positional.push_back(arg);
    }

    if (options.help || options.version) return true;
    if (positional.size() != 2) return false;
    options.instanceFile = positional[0];
    options.configFile = positional[1];
    return true;
}

// Reads comma-separated variable ids; false when one is not a number.
static bool ParseVariableList(const std::string& text, std::vector<int>& variables)
{
    std::stringstream stream(text);
    std::string item;
    while (std::getline(stream, item, ',')) {
        if (item.empty() || item.find_first_not_of("0123456789") != std::string::npos) {
            std::cout << "Invalid variable id in --watch: " << item << std::endl;
            return false;
        }
        variables.push_back(std::stoi(item));
    }
    return true;
}

// Reads the value that follows the option at index and advances index past it.
static bool ReadOptionValue(int argc, char* argv[], int& index, std::string& value)
{
    if (index + 1 >= argc) {
        std::cout << "Missing value for option: " << argv[index] << std::endl;
        return false;
    }
    value = argv[++index];
    return true;
}

static void PrintUsage(const char* program)
{
    std::cout << "Usage: " << std::endl;
    std::cout << program << " InstanceFile ConfigurationFile [options]" << std::endl;
    std::cout << "   --sol <file>          solution file (default: <instance>.<search>.sol.json)" << std::endl;
    std::cout << "   --tree <file>         branch and bound tree file (default: <instance>.<search>.tree.json)" << std::endl;
    std::cout << "   --trace <file>        execution trace file (default: <instance>.<search>.trace.jsonl)" << std::endl;
    std::cout << "   --lp <file>           writes the linear program to file and exits without solving" << std::endl;
    std::cout << "   --watch <ids>         records the lagrangian cost of these variables at each pricing, e.g. 157491,222621" << std::endl;
    std::cout << "   --set <key>=<value>   overrides a configuration value, e.g. lagrangian.maxIterations=500; repeatable" << std::endl;
    std::cout << "   --version             prints the version and exits" << std::endl;
    std::cout << "   --help                prints this message and exits" << std::endl;
}

// Loads the configuration; on failure warning tells why and the default values are used.
Configuration* LoadConfig(const std::string& configFile, const std::vector<std::string>& overrides, std::string& warning) {

    Configuration* config = new Configuration();

    try {
        if (!config->Load(configFile, overrides))
            warning = "Unable to parse file " + configFile + "; using default values";
    }
    catch (const std::exception& e) {
        warning = std::string(e.what()) + ". Unable to parse file " + configFile + "; using default values";
    }
    if (!warning.empty())
        std::cout << "Warning: " << warning << std::endl;
    return config;
}

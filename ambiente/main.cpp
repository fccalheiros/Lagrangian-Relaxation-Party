#include "main.h"

#include "Configuration.h"
#include "RGPManager.h"
#include "LagrangianRelaxation.h"
#include "RGPLagrangianRelaxation.h"

#include <fstream>
#include <iomanip>
#include <cctype>

// Major 1: master's thesis; 2: branch and bound; 3: current work. Raised by hand before each commit.
static const char* VERSION = "3.0.0";

Timer globalTimer;

int originalMain (int argc, char * argv[]) {

    CommandLineOptions options;
    int exitCode;
    if (!ReadCommandLine(argc, argv, options, exitCode))
        return exitCode;

    srand(13);

    Configuration* config = LoadConfig(options.configFile, options.overrides);
    Solver* solver;
    if (config->lagrangian.solver == RelaxationSolver::GENERIC)
        solver = new LagrangianRelaxation(config);
    else
        solver = new RGPLagrangianRelaxation(config);
    auto sorter = std::make_shared<ParallelSorter>();
    RGPManager *manager = new RGPManager(config, sorter);
    manager->GenerateProblem(&options.instanceFile[0]);
    FillDefaultFileNames(options, manager, config);

    BBTree bbTree(manager, solver, config);

    if (!options.lpFile.empty()) {
        std::ofstream file(options.lpFile);
        file << manager->PrintLP();
    }
    else {
        StartStats();
        bbTree.GO();
        EndStats();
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
}

static void StartStats() {
	globalTimer.Reset();
    std::cout << std::string(80, '-') << std::endl;
    std::cout << "Branch & Bound starting " << std::endl;
    std::cout << std::string(80, '-') << std::endl;
}
static void EndStats() {
    std::cout << std::fixed << std::setprecision(3);
    std::cout << std::endl;
    std::cout << std::string(80, '-') << std::endl;
    std::cout << "Branch & Bound finish stats" << std::endl;
    std::cout << "   Execution time: " << globalTimer.ElapsedSeconds()  << std::endl;
    std::cout << "   CPU time: " << globalTimer.CpuElapsedSeconds() << std::endl;
    std::cout << std::string(80, '-') << std::endl;
    std::cout << std::flush;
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
        else if (arg == "--lp")   { if (!ReadOptionValue(argc, argv, i, options.lpFile)) return false; }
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
    std::cout << "   --lp <file>           writes the linear program to file and exits without solving" << std::endl;
    std::cout << "   --set <key>=<value>   overrides a configuration value, e.g. lagrangian.maxIterations=500; repeatable" << std::endl;
    std::cout << "   --version             prints the version and exits" << std::endl;
    std::cout << "   --help                prints this message and exits" << std::endl;
}

Configuration* LoadConfig(const std::string& configFile, const std::vector<std::string>& overrides) {

    Configuration* config = new Configuration();

    try {
        if (!config->Load(configFile, overrides)) {
            std::cout << "Unable to Parse File: " << configFile << std::endl;
            std::cout << "Using default values: " << std::endl;
        }
    }
    catch (const std::exception& e) {
        std::cout << e.what() << std::endl;
        std::cout << "Unable to Parse File: " << configFile << std::endl;
        std::cout << "Using default values: " << std::endl;
    }

    std::cout << config->Print();
    return config;
}

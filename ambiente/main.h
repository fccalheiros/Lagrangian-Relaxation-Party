#ifndef __MAIN_H
#define __MAIN_H

#include <stdlib.h>
#include <iostream>
#include <string>
#include <vector>

#pragma warning(disable:4996)

#include "Constraint.h"
#include "LagrangianManager.h"
#include "BBTree.h"

class RGPManager;

// Arguments of the executable. Empty file names mean the default ones.
struct CommandLineOptions {
    std::string instanceFile;
    std::string configFile;
    std::string solutionFile;
    std::string treeFile;
    std::string lpFile;
    std::vector<std::string> overrides;
    bool help = false;
    bool version = false;
};

int originalMain(int argc, char* argv[]);
static void StartStats();
static void EndStats();
static bool ReadCommandLine(int argc, char* argv[], CommandLineOptions& options, int& exitCode);
static void FillDefaultFileNames(CommandLineOptions& options, RGPManager* manager, const Configuration* config);
static bool ParseCommandLine(int argc, char* argv[], CommandLineOptions& options);
static bool ReadOptionValue(int argc, char* argv[], int& index, std::string& value);
static void PrintUsage(const char* program);
Configuration* LoadConfig(const std::string& configFile, const std::vector<std::string>& overrides);

#endif


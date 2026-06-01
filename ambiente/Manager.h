#pragma once

#include <atomic>
#include <sstream>
#include <string>

class Solver;
class Configuration;
class Variable;

enum class ObjectiveSense {
    MAXIMIZE,
    MINIMIZE
};

class Manager
{
protected:

    Configuration* _config;
    Solver* _solver;

    ObjectiveSense _sense;

    float _upperBound;
    float _lowerBound;

    std::atomic<bool> _finalizationRequested;

    std::stringstream _outputStream;

public:

    Manager(Configuration* config, Solver* solver = nullptr, ObjectiveSense sense = ObjectiveSense::MINIMIZE);

    virtual ~Manager();

    // =====================================================
    // Core interface
    // =====================================================

    virtual Manager* CopyAndClean(Manager* manager = nullptr) = 0;

    virtual void Solve(float initialCost, float knownBound) = 0;

    virtual void GenerateProblem(char* inputFile) = 0;

    virtual void ReleaseRuntimeResources() = 0;

    virtual bool OptimalFound() = 0;

    virtual double TotalRunTime() const = 0;

    virtual void SetVariableForBranch(Variable* v,short int value) = 0;

    virtual void PrintSolution() {}

    virtual void FinalStats() = 0;

    virtual std::string DefaultFilePrefix() = 0;

    // =====================================================
    // Solver
    // =====================================================

    void SetSolver(Solver* solver);

    Solver* GetSolver() const;

    // =====================================================
    // Bounds
    // =====================================================

    void setUpperBound(float ub);

    void setLowerBound(float lb);

    float getUpperBound() const;

    float getLowerBound() const;

    void setPrimalBound(float bound);

    void setDualBound(float bound);

    float getPrimalBound() const;

    float getDualBound() const;

    ObjectiveSense getObjectiveSense() const;

    // =====================================================
    // Output
    // =====================================================

    std::stringstream& GetOutputStream();

    void ClearOutputStream();

    // =====================================================
    // Finalization
    // =====================================================

    virtual void RequestFinalization();

    bool IsFinalizationRequested() const;
};

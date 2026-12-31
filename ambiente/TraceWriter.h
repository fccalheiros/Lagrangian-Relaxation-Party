#pragma once

#ifndef _TRACEWRITER_H
#define _TRACEWRITER_H

#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

class Variable;
struct MILPResult;

// Execution trace: one JSON array per line, its first element the record type (see OUTPUT.md).
// Owns the trace file and also writes the short summary lines of the console.
class TraceWriter {
public:
    explicit TraceWriter(const std::string& filename);

    bool IsOpen() const;

    // Appends complete lines as one block, so blocks of different nodes never mix inside a line.
    void Write(const std::string& lines);

    void Console(const std::string& line);

    // Run-level records.
    void Version(const char* version);
    void Config(const std::string& json);
    void Warning(const std::string& text);
    void BranchAndBoundEnd(int nodes, bool optimal, float upperBound, float lowerBound, double seconds, double cpuSeconds);
    void BestSolution(const std::string& json);
    void Tree(const std::string& json);
    void Profiling(const std::string& rows);

    // Variables whose lagrangian cost is recorded at each pricing while they are priced out.
    // Set before the nodes run and only read afterwards, so it needs no lock.
    void SetWatchList(const std::vector<int>& variables);
    bool IsWatching() const { return !_watched.empty(); }
    bool IsWatched(int variable) const { return _watched.count(variable) > 0; }

    static std::string Quote(const std::string& text);

private:
    std::ofstream _file;
    std::mutex _mutex;
    std::unordered_set<int> _watched;
};

// Trace records of one node. Records are buffered and handed to the TraceWriter in blocks:
// when the buffer grows past a limit and when the node ends. All methods are thread-safe.
class NodeTrace {
public:
    NodeTrace() = default;
    ~NodeTrace();

    // Records written before attaching stay in the buffer and go with the next block.
    void Attach(TraceWriter* writer, int node);
    TraceWriter* GetWriter() const { return _writer; }
    void Clear();
    void Flush();

    // Iteration that events written from now on belong to.
    void SetIteration(int iteration);

    // Problem, written by the root manager while it builds the model.
    void ProblemStats(int width, int height, int points, int originalVariables, int firstReduction,
        int secondReduction, int startingVariables, size_t constraints, double nonZeros);
    void InstancePoints(const std::string& points, const std::string& gridX, const std::string& gridY);
    void EliminatedConstraints(const std::string& constraints);

    // Node.
    void RootStart();
    void NodeStart(int father, int branchVariable, float branchCost, int branchValue, float initialCost);
    void NodeEnd(float upperBound, float lowerBound, bool optimal);
    void NodeSolverStats(int iterations, float upperBound, float lowerBound, bool optimal, int cutsFound,
        int cutsInserted, int cutsRemoved, int cutsFinal, int valueGatePasses, int gapGatePasses,
        float maxFixedRatio, double seconds, double cpuSeconds);
    // Variables with cost and Lagrangian cost: "rs" relaxed solution, "is" incumbent of the node.
    void Variables(const char* type, const std::vector<Variable*>& variables);

    // Iteration row: the values come in parts and Cuts writes the row.
    void IterationValues(float upperBound, float lowerBound, float multiplierSum, float relaxedValue,
        float alpha, int fixed, int active, size_t total);
    void Heuristic(int uncovered, float cost, long position);
    void Cuts(size_t count);

    // Events inside an iteration.
    void Fixing(int fixed, size_t considered);
    void FixingStopped();
    void Dif2(int variable, float bound, int selected, float relaxedValue);
    void CutsAfterReduction(size_t count);
    // Pricing: the entry limit goes with the price-in and price-watch records of the same pricing.
    void PricingLimit(float limit);
    bool IsWatching() const { return _writer != nullptr && _writer->IsWatching(); }
    bool IsWatched(int variable) const { return _writer != nullptr && _writer->IsWatched(variable); }
    void WatchedVariable(int variable, float lagrangianCost);
    // Writes the costs of the watched variables of this pricing, when there are any.
    void CommitPriceWatch();
    void PricedIn(int variable, float cost, float lagrangianCost);
    void CommitPriceIn(size_t count);
    void CommitPriceOut(size_t count);
    void MultipliersReset();
    // Residual MILP solved in the node; constraints does not include the cuts.
    void MILP(size_t variables, size_t constraints, size_t cuts, const MILPResult& result);
    void Incumbent(float value, const std::string& variables);
    void FinalizationRequested();
    void ReducedLP(const std::string& file);
    void Message(const std::string& text);

private:
    // Starts an event record: type, node and iteration.
    void BeginEvent(const char* type);
    void EndRecord();
    void FlushIfFull();
    void FlushLocked();

    static const size_t FLUSH_SIZE = 4 * 1024;

    std::mutex _mutex;
    TraceWriter* _writer = nullptr;
    int _node = 0;
    int _iteration = 0;
    std::ostringstream _buffer;

    bool _rowOpen = false;
    float _rowMultiplierSum = 0.0f;
    float _rowRelaxedValue = 0.0f;
    std::string _rowHeuristic;

    bool _hasState = false;
    float _upperBound = 0.0f;
    float _lowerBound = 0.0f;
    float _alpha = 0.0f;
    int _fixed = 0;
    int _active = 0;
    size_t _total = 0;

    bool _hasHeuristic = false;
    int _heuristicUncovered = 0;
    float _heuristicCost = 0.0f;
    long _heuristicPosition = 0;

    std::string _pricedIn;
    std::string _watchedCosts;
    bool _hasPricingLimit = false;
    float _pricingLimit = 0.0f;
};

#endif

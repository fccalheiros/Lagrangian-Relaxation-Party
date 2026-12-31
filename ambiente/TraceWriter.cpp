#include "TraceWriter.h"
#include "MILP/MILPSolver.h"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <thread>

#include "Time.h"
#include "Variable.h"

// =====================================================
// TraceWriter
// =====================================================

TraceWriter::TraceWriter(const std::string& filename)
    : _file(filename, std::ios::out | std::ios::binary)
{
}

bool TraceWriter::IsOpen() const
{
    return _file.is_open();
}

void TraceWriter::SetWatchList(const std::vector<int>& variables)
{
    _watched.clear();
    _watched.insert(variables.begin(), variables.end());
}

void TraceWriter::Write(const std::string& lines)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _file << lines;
    _file.flush();
}

void TraceWriter::Console(const std::string& line)
{
    std::lock_guard<std::mutex> lock(_mutex);
    std::cout << line << std::endl;
}

void TraceWriter::Version(const char* version)
{
    Write("[\"vr\"," + Quote(version) + "]\n");
}

void TraceWriter::Config(const std::string& json)
{
    Write("[\"cf\"," + json + "]\n");
}

void TraceWriter::Warning(const std::string& text)
{
    Write("[\"wn\"," + Quote(text) + "]\n");
}

void TraceWriter::BranchAndBoundEnd(int nodes, bool optimal, float upperBound, float lowerBound, double seconds, double cpuSeconds)
{
    std::ostringstream record;
    record << "[\"be\"," << nodes << "," << (optimal ? "true" : "false") << "," << upperBound << ","
           << lowerBound << "," << seconds << "," << cpuSeconds << "]\n";
    Write(record.str());

    std::ostringstream line;
    line << "Branch & Bound end: ";
    if (optimal) line << "optimal " << upperBound;
    else         line << "best " << upperBound << ", lower bound " << lowerBound;
    line << ", " << nodes << " nodes, " << seconds << " s (CPU " << cpuSeconds << " s)";
    Console(line.str());
}

void TraceWriter::BestSolution(const std::string& json)
{
    Write("[\"bs\"," + json + "]\n");
}

void TraceWriter::Tree(const std::string& json)
{
    Write("[\"tr\"," + json + "]\n");
}

void TraceWriter::Profiling(const std::string& rows)
{
    Write("[\"pf\"," + rows + "]\n");
}

std::string TraceWriter::Quote(const std::string& text)
{
    std::string quoted = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') quoted += '\\';
        if (c == '\n') { quoted += "\\n"; continue; }
        if (c == '\r') continue;
        quoted += c;
    }
    return quoted + "\"";
}

// =====================================================
// NodeTrace
// =====================================================

NodeTrace::~NodeTrace()
{
    Flush();
}

void NodeTrace::Attach(TraceWriter* writer, int node)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _writer = writer;
    _node = node;
}

void NodeTrace::Clear()
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer.str("");
    _buffer.clear();
    _rowOpen = false;
    _pricedIn.clear();
}

void NodeTrace::Flush()
{
    std::lock_guard<std::mutex> lock(_mutex);
    FlushLocked();
}

void NodeTrace::FlushLocked()
{
    if (_writer == nullptr || _buffer.tellp() <= 0)
        return;
    _writer->Write(_buffer.str());
    _buffer.str("");
    _buffer.clear();
}

void NodeTrace::FlushIfFull()
{
    if (static_cast<size_t>(_buffer.tellp()) >= FLUSH_SIZE)
        FlushLocked();
}

void NodeTrace::SetIteration(int iteration)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _iteration = iteration;
}

void NodeTrace::BeginEvent(const char* type)
{
    _buffer << "[\"" << type << "\"," << _node << "," << _iteration;
}

void NodeTrace::EndRecord()
{
    _buffer << "]\n";
    FlushIfFull();
}

// ---------------- Problem ----------------

void NodeTrace::ProblemStats(int width, int height, int points, int originalVariables, int firstReduction,
    int secondReduction, int startingVariables, size_t constraints, double nonZeros)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer << "[\"pb\"," << width << "," << height << "," << points << "," << originalVariables << ","
            << firstReduction << "," << secondReduction << "," << startingVariables << "," << constraints << ","
            << std::fixed << std::setprecision(0) << nonZeros << std::defaultfloat << std::setprecision(6);
    EndRecord();
}

void NodeTrace::InstancePoints(const std::string& points, const std::string& gridX, const std::string& gridY)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer << "[\"pt\"," << points << "," << gridX << "," << gridY;
    EndRecord();
}

void NodeTrace::EliminatedConstraints(const std::string& constraints)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer << "[\"ec\"," << constraints;
    EndRecord();
}

// ---------------- Node ----------------

void NodeTrace::RootStart()
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer << "[\"n\"," << _node << ",null,null,null,null,0," << std::this_thread::get_id() << ","
            << TraceWriter::Quote(Timer::CurrentDateTimeMs());
    EndRecord();
    if (_writer != nullptr)
        _writer->Console("Node 0 start");
}

void NodeTrace::NodeStart(int father, int branchVariable, float branchCost, int branchValue, float initialCost)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer << "[\"n\"," << _node << "," << father << "," << branchVariable << "," << branchCost << ","
            << branchValue << "," << initialCost << "," << std::this_thread::get_id() << ","
            << TraceWriter::Quote(Timer::CurrentDateTimeMs());
    EndRecord();
    if (_writer != nullptr) {
        std::ostringstream line;
        line << "Node " << _node << " start (father " << father << ", x" << branchVariable << " = " << branchValue << ")";
        _writer->Console(line.str());
    }
}

void NodeTrace::NodeEnd(float upperBound, float lowerBound, bool optimal)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer << "[\"e\"," << _node << "," << upperBound << "," << lowerBound << "," << (optimal ? "true" : "false")
            << "," << std::this_thread::get_id() << "," << TraceWriter::Quote(Timer::CurrentDateTimeMs());
    EndRecord();
    FlushLocked();
    if (_writer != nullptr) {
        std::ostringstream line;
        line << "Node " << _node << " end: UB " << upperBound << " LB " << lowerBound << (optimal ? " optimal" : "");
        _writer->Console(line.str());
    }
}

void NodeTrace::NodeSolverStats(int iterations, float upperBound, float lowerBound, bool optimal, int cutsFound,
    int cutsInserted, int cutsRemoved, int cutsFinal, int valueGatePasses, int gapGatePasses,
    float maxFixedRatio, double seconds, double cpuSeconds)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer << "[\"ns\"," << _node << "," << iterations << "," << upperBound << "," << lowerBound << ","
            << (optimal ? "true" : "false") << "," << cutsFound << "," << cutsInserted << "," << cutsRemoved << ","
            << cutsFinal << "," << valueGatePasses << "," << gapGatePasses << "," << maxFixedRatio << ","
            << seconds << "," << cpuSeconds;
    EndRecord();
}

void NodeTrace::Variables(const char* type, const std::vector<Variable*>& variables)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _buffer << "[\"" << type << "\"," << _node << ",[";
    for (size_t i = 0; i < variables.size(); i++) {
        _buffer << (i > 0 ? "," : "") << "[" << variables[i]->getName() << "," << variables[i]->getCost() << ",";
        if (std::isnan(variables[i]->getLagrangianCost())) _buffer << "null";
        else                                               _buffer << variables[i]->getLagrangianCost();
        _buffer << "]";
    }
    _buffer << "]";
    EndRecord();
}

// ---------------- Iteration ----------------

void NodeTrace::IterationValues(float upperBound, float lowerBound, float multiplierSum, float relaxedValue,
    float alpha, int fixed, int active, size_t total)
{
    std::lock_guard<std::mutex> lock(_mutex);
    bool changed = !_hasState || upperBound != _upperBound || lowerBound != _lowerBound || alpha != _alpha
        || fixed != _fixed || active != _active || total != _total;
    if (changed) {
        _hasState = true;
        _upperBound = upperBound;
        _lowerBound = lowerBound;
        _alpha = alpha;
        _fixed = fixed;
        _active = active;
        _total = total;
        BeginEvent("s");
        _buffer << "," << upperBound << "," << lowerBound << "," << alpha << "," << fixed << "," << active << "," << total;
        EndRecord();
    }
    _rowOpen = true;
    _rowMultiplierSum = multiplierSum;
    _rowRelaxedValue = relaxedValue;
    _rowHeuristic.clear();
}

void NodeTrace::Heuristic(int uncovered, float cost, long position)
{
    std::lock_guard<std::mutex> lock(_mutex);
    if (_hasHeuristic && uncovered == _heuristicUncovered && cost == _heuristicCost && position == _heuristicPosition) {
        _rowHeuristic = "1";
        return;
    }
    _hasHeuristic = true;
    _heuristicUncovered = uncovered;
    _heuristicCost = cost;
    _heuristicPosition = position;
    std::ostringstream value;
    value << "[" << uncovered << "," << cost << "," << position << "]";
    _rowHeuristic = value.str();
}

void NodeTrace::Cuts(size_t count)
{
    std::lock_guard<std::mutex> lock(_mutex);
    if (!_rowOpen)
        return;
    _buffer << "[" << _node << "," << _iteration << "," << _rowMultiplierSum << "," << _rowRelaxedValue << "," << count;
    if (!_rowHeuristic.empty())
        _buffer << "," << _rowHeuristic;
    _rowOpen = false;
    EndRecord();
}

// ---------------- Events ----------------

void NodeTrace::Fixing(int fixed, size_t considered)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("f");
    _buffer << "," << fixed << "," << considered;
    EndRecord();
}

void NodeTrace::FixingStopped()
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("f");
    EndRecord();
}

void NodeTrace::Dif2(int variable, float bound, int selected, float relaxedValue)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("d2");
    _buffer << "," << variable << "," << bound << "," << selected << "," << relaxedValue;
    EndRecord();
}

void NodeTrace::CutsAfterReduction(size_t count)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("k");
    _buffer << "," << count;
    EndRecord();
}

void NodeTrace::PricedIn(int variable, float cost, float lagrangianCost)
{
    std::lock_guard<std::mutex> lock(_mutex);
    std::ostringstream entry;
    entry << (_pricedIn.empty() ? "" : ",") << "[" << variable << "," << cost << "," << lagrangianCost << "]";
    _pricedIn += entry.str();
}

void NodeTrace::PricingLimit(float limit)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _hasPricingLimit = true;
    _pricingLimit = limit;
}

void NodeTrace::WatchedVariable(int variable, float lagrangianCost)
{
    std::lock_guard<std::mutex> lock(_mutex);
    std::ostringstream entry;
    entry << (_watchedCosts.empty() ? "" : ",") << "[" << variable << "," << lagrangianCost << "]";
    _watchedCosts += entry.str();
}

void NodeTrace::CommitPriceWatch()
{
    std::lock_guard<std::mutex> lock(_mutex);
    if (_watchedCosts.empty())
        return;
    BeginEvent("pw");
    _buffer << ",";
    if (_hasPricingLimit) _buffer << _pricingLimit;
    else                  _buffer << "null";
    _buffer << ",[" << _watchedCosts << "]";
    _watchedCosts.clear();
    EndRecord();
}

// The limit is null when the solver did not report one.
void NodeTrace::CommitPriceIn(size_t count)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("ci");
    _buffer << "," << count << ",";
    if (_hasPricingLimit) _buffer << _pricingLimit;
    else                  _buffer << "null";
    _buffer << ",[" << _pricedIn << "]";
    _pricedIn.clear();
    _hasPricingLimit = false;
    EndRecord();
}

void NodeTrace::CommitPriceOut(size_t count)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("co");
    _buffer << "," << count;
    EndRecord();
}

void NodeTrace::MILP(size_t variables, size_t constraints, size_t cuts, const MILPResult& result)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("mi");
    _buffer << "," << variables << "," << constraints << "," << cuts
            << "," << TraceWriter::Quote(MILPStatusName(result.status)) << ",";
    if (!result.solution.empty()) _buffer << result.value; else _buffer << "null";
    _buffer << ",";
    if (result.hasBound) _buffer << result.bound; else _buffer << "null";
    _buffer << "," << result.seconds << "," << result.nodes << "," << result.simplexIterations << "," << result.solutions;
    EndRecord();
}

void NodeTrace::MultipliersReset()
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("rm");
    EndRecord();
}

void NodeTrace::Incumbent(float value, const std::string& variables)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("ic");
    _buffer << "," << value << "," << variables;
    EndRecord();
    if (_writer != nullptr) {
        std::ostringstream line;
        line << "Incumbent " << value << " (node " << _node << ")";
        _writer->Console(line.str());
    }
}

void NodeTrace::FinalizationRequested()
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("fr");
    EndRecord();
}

void NodeTrace::ReducedLP(const std::string& file)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("lp");
    _buffer << "," << TraceWriter::Quote(file);
    EndRecord();
}

void NodeTrace::Message(const std::string& text)
{
    std::lock_guard<std::mutex> lock(_mutex);
    BeginEvent("ms");
    _buffer << "," << TraceWriter::Quote(text);
    EndRecord();
}

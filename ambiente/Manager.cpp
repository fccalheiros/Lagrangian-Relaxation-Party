#include "Manager.h"

#include "Solver.h"
#include "Configuration.h"
#include "Time.h"

Manager::Manager(Configuration* config, Solver* solver, ObjectiveSense sense)  :
    _config(config),
    _solver(solver),
    _sense(sense),
    _upperBound(0),
    _lowerBound(0),
    _finalizationRequested(false)
{
}

Manager::~Manager()
{
}

// =====================================================
// Solver
// =====================================================

void Manager::SetSolver(Solver* solver)
{
    _solver = solver;
}

Solver* Manager::GetSolver() const
{
    return _solver;
}

// =====================================================
// Bounds
// =====================================================

void Manager::setUpperBound(float ub)
{
    _upperBound = ub;
}

void Manager::setLowerBound(float lb)
{
    _lowerBound = lb;
}

float Manager::getUpperBound() const
{
    return _upperBound;
}

float Manager::getLowerBound() const
{
    return _lowerBound;
}

void Manager::setPrimalBound(float bound)
{
    if (_sense == ObjectiveSense::MINIMIZE) {
        setUpperBound(bound);
    }
    else {
        setLowerBound(bound);
    }
}

void Manager::setDualBound(float bound)
{
    if (_sense == ObjectiveSense::MINIMIZE) {
        setLowerBound(bound);
    }
    else {
        setUpperBound(bound);
    }
}

float Manager::getPrimalBound() const
{
    if (_sense == ObjectiveSense::MINIMIZE) {
        return getUpperBound();
    }

    return getLowerBound();
}

float Manager::getDualBound() const
{
    if (_sense == ObjectiveSense::MINIMIZE) {
        return getLowerBound();
    }

    return getUpperBound();
}

ObjectiveSense Manager::getObjectiveSense() const
{
    return _sense;
}

// =====================================================
// Output
// =====================================================

std::stringstream& Manager::GetOutputStream()
{
    return _outputStream;
}

void Manager::ClearOutputStream()
{
    _outputStream.str("");
    _outputStream.clear();
}

// =====================================================
// Finalization
// =====================================================

void Manager::RequestFinalization()
{
    PROFILE_COUNTER("STATS", "FinalizationRequested");
    _finalizationRequested.store(true);
    _outputStream << "Finalization requested." << std::endl;
}

bool Manager::IsFinalizationRequested() const
{
    return _finalizationRequested.load();
}

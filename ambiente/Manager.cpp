#include "Manager.h"

#include "Solver.h"
#include "Configuration.h"
#include "Time.h"
#include "Variable.h"
#include "Constraint.h"
#include <functional>

Manager::Manager(Configuration* config, Solver* solver, ObjectiveSense sense, std::shared_ptr<ParallelSorter> sorter, size_t max_sort_depth)  :
    _config(config),
    _solver(solver),
    _sense(sense),
    _upperBound(0),
    _lowerBound(0),
    _finalizationRequested(false),
    _max_sort_depth(max_sort_depth),
    _sorter(sorter),
    _variableCount(0),
    _countFixed(0),
    _countFixedPartial(0),
    _countConstraints(0),
    _cutsInserted(0),
    _cutsFound(0),
    _cutsRemoved(0)
{
}

Manager::~Manager()
{
    Manager::ReleaseRuntimeResources();
    for (Variable* var : _incumbentSolution) {
        delete var;
    }
    for (Variable* var : _branchFixedToOne) {
        delete var;
    }
}

void Manager::ReleaseRuntimeResources()
{
    for (Variable* var : _variables) {
        delete var;
    }
    for (Constraint* constraint : _constraints) {
        delete constraint;
    }
    for (Constraint* cut : _cuts) {
        delete cut;
    }

    _variables.clear();
    std::vector<Constraint*>().swap(_constraints);
    std::vector<Constraint*>().swap(_cuts);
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
// Variables
// =====================================================

void Manager::InsertVariable(Variable* var)
{
    size_t i = _variables.size();
    size_t j = _variables.capacity();
    if (i == j) {
        i = static_cast<size_t>(2 * i);
        _variables.reserve(i);
    }
    _variables.push_back(var);
}

void Manager::RemoveVariable(VariableIterator& it)
{
    delete *it;
    _variables.erase(it);
}

void Manager::FixVariable(VariableIterator var)
{
    auto* v = *var;
    if (v->IsFixed()) return;

    if (v->IsPricedOut())
        _variables.MovePricedOutToFixed(var);
    else
        _variables.MoveActiveToFixed(var);
    _countFixed++;
    _countFixedPartial++;
}

void Manager::UnfixVariable(VariableIterator var)
{
    auto* v = *var;

    // Do nothing if variable is not fixed
    if (!v->IsFixed()) return;

    _variables.MoveFixedToActive(var);

    _countFixed--;
    _countFixedPartial--;
}

void Manager::PriceOutVariable(VariableIterator var)
{
    _variables.MoveActiveToPricedOut(var);
}

void Manager::PriceInVariable(VariableIterator var)
{
    auto* v = *var;

    // Do nothing if variable is not priced-out
    if (!v->IsPricedOut()) return;

    _variables.MovePricedOutToActive(var);
}

void Manager::MarkVariableForPriceIn(VariableIterator var)
{
    (*var)->logicalPriceIn();
}

void Manager::MarkVariableForPriceOut(VariableIterator var)
{
    (*var)->logicalPriceOut();
}

void Manager::CommitPriceIn()
{
    auto count = _variables.CommitPriceIn(
        [](Variable* v) {
            return v->IsMarkedForPriceIn();
        }
    );

    _outputStream << "Commited Price In Variables: " << count << std::endl;
}

void Manager::CommitPriceOut()
{
    auto count = _variables.CommitPriceOut(
        [](Variable* v) {
            return v->IsMarkedForPriceOut();
        }
    );

    _outputStream << "Commited Price Out Variables: " << count << std::endl;
}

void Manager::MarkVariableForFixing(VariableIterator var)
{
    (*var)->logicalFix();
}

void Manager::CommitFixing()
{
    int count = static_cast<int>(_variables.CommitFixing(std::mem_fn(&Variable::IsMarkedForFixing)));
    _countFixed += count;
    _countFixedPartial += count;
}

void Manager::GetActiveVariablesRange(VariableIterator& begin, VariableIterator& end)
{
    auto range = _variables.ActiveRange();
    begin = range.first;
    end = range.second;
}

void Manager::GetZeroFixedVariablesRange(VariableIterator& begin, VariableIterator& end)
{
    auto range = _variables.FixedRange();
    begin = range.first;
    end = range.second;
}

void Manager::GetPricedOutVariablesRange(VariableIterator& begin, VariableIterator& end)
{
    auto range = _variables.PricedOutRange();
    begin = range.first;
    end = range.second;
}

void Manager::TestVariableVector()
{

    VariableIterator vBegin, vIt, vEnd;
    int i = 1;
    for (GetActiveVariablesRange(vBegin, vIt); vIt != vBegin; vIt--) {
        if (i % 7 == 0) {
            FixVariable(vIt);
        }
        else if (i % 13 == 0) {
            PriceOutVariable(vIt);
        }
        i++;
    }

    i = 1;
    for (GetPricedOutVariablesRange(vIt, vEnd); vIt != vEnd; vIt++) {
        if (i % 11 == 0) {
            MarkVariableForPriceIn(vIt);
        }	
        i++;    
    }
    CommitPriceIn();

    i = 1;
    for (GetActiveVariablesRange(vBegin, vIt); vIt != vBegin; vIt--) {
        if (i % 23 == 0) {
            MarkVariableForPriceOut(vIt);
        }
        i++;
    }
    CommitPriceOut();

    int active = 0;
    for (GetActiveVariablesRange(vIt, vEnd); vIt != vEnd; vIt++) {
        if ((*vIt)->IsFixed() || (*vIt)->IsPricedOut()) {
            _outputStream << std::endl << "Achei uma variável errada na zona de ativas: ";
            _outputStream << (*vIt)->IsFixed() << " - " << (*vIt)->IsPricedOut();
            return;
        }
        active++;
    }

    int fixed = 0;
    for (GetZeroFixedVariablesRange(vIt, vEnd); vIt != vEnd; vIt++) {
        if (!(*vIt)->IsFixed() || (*vIt)->IsPricedOut()) {
            _outputStream << std::endl << "Achei uma variável errada na zona de fixas" << std::endl;
            _outputStream << (*vIt)->IsFixed() << " - " << (*vIt)->IsPricedOut() ;
            return;
        }
        fixed++;
    }

    int pricedout = 0;
    for (GetPricedOutVariablesRange(vIt, vEnd); vIt != vEnd; vIt++) {
        if ((*vIt)->IsFixed() || !(*vIt)->IsPricedOut()) {
            _outputStream << std::endl << "Achei uma variável errada na zona de priced out" << std::endl;
            _outputStream << (*vIt)->IsFixed() << " - " << (*vIt)->IsPricedOut();
            return;
        }
        pricedout++;
    }
    _outputStream << std::endl << "vector ok. Active: " << active << " Fixed: " << fixed << " PricedOut: " << pricedout << std::endl;
}

std::string Manager::PrintVariableVector(const std::vector<Variable*>& s)
{
    std::stringstream work;

    for (Variable* var : s) {
        var->Print(work);
    }
    return work.str();
}

// =====================================================
// Constraints
// =====================================================

void Manager::InsertConstraint(Constraint *restricao) {
    _constraints.push_back(restricao);
    _countConstraints++;
}

// Use only with regular constraints 
// Dont use with cuts
void Manager::MarkConstraintForDeletion(Variable* var) {

    int set = 0;
    ConstraintIterator it = var->_constraints.begin();
    ConstraintIterator end = var->_constraints.end();

    for (; it != end; it++) {
        (*it)->LogicalDelete();
        set++;
    }
    _countConstraints = static_cast<int>(_constraints.size() - set);
    _outputStream << "Restricoes Marcadas: " << set << std::endl;
}

void Manager::RemoveConstraint(ConstraintIterator &it) {
    delete *it;
    _constraints.erase(it);
    _countConstraints--;
}

void Manager::GetConstraintRange(ConstraintIterator &begin, ConstraintIterator &end){
    begin = _constraints.begin();
    end    = _constraints.end();
}

Constraint * Manager::getConstraint (int i) {
    return _constraints[i];
}

void Manager::CoveredConstraints(Variable *var, std::vector <Constraint *> &linhas) {

    ConstraintIterator rest,fim;

    linhas.erase(linhas.begin(),linhas.end());
    GetConstraintRange(rest,fim); 

    for (; rest != fim; rest++) {
        if ( (*rest)->getCoefficient(var) != 0 ) 
            linhas.push_back( (*rest) );
    }

}

void Manager::CleanupDeletedConstraints() {
    
    VariableIterator vIt, vEnd;
    ConstraintIterator cIt, cFirst;
	
    // Remove from variables
    for (GetActiveVariablesRange(vIt, vEnd); vIt != vEnd; ++vIt) {

        auto& constraints = (*vIt)->_constraints;
            
        for (auto it = constraints.begin(); it != constraints.end(); ) {
            if ((*it)->LogicalDeleted()) {
                it = constraints.erase(it);
            }
            else {
                ++it;
            }
        }
    }

	//remove from regular constraints
    GetConstraintRange(cFirst, cIt);
    for (; cIt != _constraints.begin(); ) {
		auto current = std::prev(cIt);
        if ((*current)->LogicalDeleted()) {
            cIt =_constraints.erase(current);
            --_countConstraints;
        }
        else
        {
            cIt = current;
        }
    
    }

}

// =====================================================
// Cuts
// =====================================================

void Manager::InsertCut(Constraint *constraint) {
    ConstraintIterator begin;
    ConstraintIterator end;
    _cutsFound++;

    for (GetCutsRange(begin, end); begin != end; begin++) {
        if ( (*begin)->Compare(constraint) )
            return; 
    }

    constraint->SortVariablesByName();
    _cutsInserted++;
    _cuts.push_back(constraint);
}

void Manager::RemoveCut(ConstraintIterator &it) {
    delete *it;
    _cuts.erase(it);
    _cutsRemoved++;
}

void Manager::GetCutsRange(ConstraintIterator &begin, ConstraintIterator &end){
    begin = _cuts.begin();
    end    = _cuts.end();
}

Constraint * Manager::getCut (int i) {
    return _cuts[i];
}

// =====================================================
// Incumbent
// =====================================================

void Manager::StoreIncumbent(const std::vector<Variable*>& solution)
{
    for (Variable* var : _incumbentSolution) {
        delete var;
    }
    _incumbentSolution.clear();

    for (Variable* var : solution) {
        _incumbentSolution.push_back(var->CopyAndClean(NULL));
    }
}

void Manager::AddToIncumbent(Variable* var)
{
    _incumbentSolution.push_back(var->CopyAndClean(NULL));
}

std::vector<Variable*>& Manager::GetIncumbentSolution()
{
    return _incumbentSolution;
}

void Manager::StoreBranchFixedToOne(const std::vector<Variable*>& variables)
{
    for (Variable* var : _branchFixedToOne) {
        delete var;
    }
    _branchFixedToOne.clear();

    for (Variable* var : variables) {
        _branchFixedToOne.push_back(var->CopyAndClean(NULL));
    }
}

void Manager::AddBranchFixedToOne(Variable* var)
{
    _branchFixedToOne.push_back(var->CopyAndClean(NULL));
}

const std::vector<Variable*>& Manager::GetBranchFixedToOne() const
{
    return _branchFixedToOne;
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

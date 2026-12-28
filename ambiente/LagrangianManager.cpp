#include "LagrangianManager.h"
#include "LagrangianRelaxation.h"
#include "Solver.h"
#include <sstream>
#include <iomanip>
#include <fstream>

LagrangianManager::LagrangianManager(Configuration* config, Solver * solver, std::shared_ptr<ParallelSorter> sorter, ObjectiveSense  direction, size_t max_sort_depth, size_t estimated_variable_count):
    Manager(config, solver, direction, sorter, max_sort_depth),
    _countConstraintsND(0)
{   
    setLowerBound(static_cast<float>(_config->numerical.minusInfinity));
    setUpperBound(static_cast<float>(_config->numerical.plusInfinity));
    _variables.reserve(estimated_variable_count);
   
}

LagrangianManager::LagrangianManager(Configuration* config, std::shared_ptr<ParallelSorter> sorter, ObjectiveSense direction)
    : LagrangianManager(config, nullptr, sorter, direction, 4) {
}


LagrangianManager::LagrangianManager(LagrangianManager* m)
    : LagrangianManager(m->_config, nullptr, m->_sorter, m->_sense, m->_max_sort_depth)
{
    _nonZeroCount = m->_nonZeroCount;
    _variableCount = m->_variableCount; // ajuste específico
}


// Copies the problem into a new manager. Fixed variables are dropped unless dropFixed is false;
// priced-out variables are copied as active unless keepPricedOut is true.
LagrangianManager* LagrangianManager::CopyAndClean(Manager* manager, bool dropFixed, bool keepPricedOut) {
    LagrangianManager* m = static_cast<LagrangianManager*>(manager);
    if (m == NULL) {
        m = new LagrangianManager(this);
    }
    else 
    {
        m->_upperBound           = static_cast<float>(_config->numerical.plusInfinity);
        m->_lowerBound           = static_cast<float>(_config->numerical.minusInfinity);
        m->_solver               = nullptr;
        m->_sense            = _sense;
        m->_countConstraints     = 0;
        m->_countConstraintsND   = 0;
        m->_cutsInserted         = 0;
        m->_cutsFound            = 0;
        m->_cutsRemoved          = 0;
        m->_countFixed           = 0;
        m->_countFixedPartial    = 0;
        m->_variableCount       = _variableCount;
        m->_config               = _config;
    }

    VariableIterator var, varFim;
    ConstraintIterator rest, restFim;

	m->_constraints.reserve(_constraints.size());
    GetConstraintRange(rest, restFim);
    for (; rest != restFim; rest++) {
        m->InsertConstraint((*rest)->CopyAndClean(NULL));
    }

	m->_constraintsND.reserve(_constraintsND.size());
    GetNDConstraintRange(rest, restFim);
    for (; rest != restFim; rest++) {
        m->InsertConstraintND((*rest)->CopyAndClean(NULL));
    }

    size_t activeCount = static_cast<size_t>(getActiveVariablesCount());
    size_t pricedOutCount = static_cast<size_t>(getPricedOutVariablesCount());
    size_t fixedCount = dropFixed ? 0 : static_cast<size_t>(getZeroFixedVariablesCount());
	m->_variables.reserve(activeCount + pricedOutCount + fixedCount);

    GetActiveVariablesRange(var, varFim);
    for (; var != varFim; var++)
        CopyVariableTo(m, var);

    GetPricedOutVariablesRange(var, varFim);
    for (; var != varFim; var++)
        CopyVariableTo(m, var);

    if (!dropFixed) {
        GetZeroFixedVariablesRange(var, varFim);
        for (; var != varFim; var++)
            CopyVariableTo(m, var);
    }

    //cuts are not copied
    m->StoreBranchFixedToOne(_branchFixedToOne);

    m->setUpperBound(getUpperBound());
    m->_variableCount = static_cast<int>(m->_variables.size());
    m->_variables.InitAllActive();

    // Fixed copies are last, so fixing them from the back keeps the order.
    for (size_t i = 1; i <= fixedCount; i++)
        m->FixVariable(m->_variables.end() - i);

    if (keepPricedOut) {
        VariableIterator it = m->_variables.begin() + activeCount;
        for (size_t i = 0; i < pricedOutCount; i++, it++)
            m->MarkVariableForPriceOut(it);
        m->CommitPriceOut();
    }
    m->ClearOutputStream();

    return m;
}

void LagrangianManager::CopyVariableTo(LagrangianManager* m, VariableIterator source) {
    //copy variable
    Variable* v = (*source)->CopyAndClean(NULL);
    m->InsertVariable(v);

    //insert in restrictions
    ConstraintIterator cIt = (*source)->_constraints.begin();
    ConstraintIterator cEnd = (*source)->_constraints.end();
    for (; cIt != cEnd; cIt++)
        v->addConstraint(m->_constraints[(*cIt)->_index]);

    //Insert the copied variable in best solution vector if it was in the source manager best solution.

    VariableIterator bestSolutionIt = _incumbentSolution.begin();
    m->_incumbentSolution.reserve(_incumbentSolution.size());
    for (; bestSolutionIt != _incumbentSolution.end(); bestSolutionIt++)
        if ((*bestSolutionIt)->_name == v->_name) {
            m->_incumbentSolution.push_back(v->CopyAndClean(NULL));
            break;
        }
}

LagrangianManager::~LagrangianManager() {
    ReleaseRuntimeResources();
}


void LagrangianManager::ReleaseRuntimeResources() {

    for (Constraint* constraint : _constraintsND) {
        delete constraint;
    }
    std::vector<Constraint*>().swap(_constraintsND);

    Manager::ReleaseRuntimeResources();
}

void LagrangianManager::GenerateProblem(char* arq) {
    ReadProblem(arq);
    CreateProblem();
    FinalizeProblemCreation();
    PostProblemCreationPriceOut();
    CommitPriceOut();
    //TestVariableVector();
}

void LagrangianManager::FinalizeProblemCreation() {

    _variables.shrink_to_fit();
    _variables.InitAllActive();

    CleanupDeletedConstraints();

    for (int i = 0; i < _countConstraints; i++) {
        _constraints[i]->_index = i;
    }

    VariableIterator vIt, vEnd;
    for (GetActiveVariablesRange(vIt, vEnd); vIt != vEnd; vIt++) {
        (*vIt)->ResetCoveredConstraints();
    }
  
}

void LagrangianManager::ResetLagrangianCosts() {
	ConstraintIterator cIt, cEnd;
    GetConstraintRange(cIt, cEnd);
    for (; cIt != cEnd; cIt++) {
		(*cIt)->setLagrangian(0.0f);
    }
    GetCutsRange(cIt, cEnd);
    for (; cIt != cEnd; cIt++) {
		(*cIt)->setLagrangian(0.0f);
    }
	setDualBound(static_cast<float>(_config->numerical.minusInfinity));
}

void LagrangianManager::UpdateBounds(float valRelaxado, float valHeuristica, std::vector <Variable *> &solHeu, bool resHeuristica){

    float LI = getLowerBound();

    if ( _sense == ObjectiveSense ::MINIMIZE ) {   
        if ( valRelaxado > LI ) 
            setLowerBound(valRelaxado);
        if ( resHeuristica ) 
            if ( valHeuristica <= getUpperBound() ) {
                bool improved = valHeuristica < getUpperBound();
	            setUpperBound(valHeuristica);
                StoreIncumbent(solHeu);
                if (improved)
                    OnIncumbentImproved(valHeuristica);
            }
    }
    else {
        if ( valRelaxado < getUpperBound() )  
            setUpperBound(valRelaxado);
        if ( resHeuristica ) 
            if ( valHeuristica >= LI ) {
                bool improved = valHeuristica > LI;
    	        setLowerBound(valHeuristica);
                StoreIncumbent(solHeu);
                if (improved)
                    OnIncumbentImproved(valHeuristica);
            }
     }
}


void LagrangianManager::Solve(float InitialCost, float KnownBound ) { 
  
	PROFILE("TOTAL", "Solve");

    bool shouldStop = false;
    bool primalFound;
    VariableSet relaxedSolution;
    VariableSet primalSolution;
    float relaxedValue;
    float primalValue;
      
    _solver->SetManager(this);  
    _solver->Inicializacao();
    setPrimalBound(KnownBound);
    _bestValidLowerBound = static_cast<float>(_config->numerical.minusInfinity);
    _hasUnvalidatedIteration = false;

    while ( ! shouldStop ) {   
        CleanUp();
        CustomProcessing();
        _solver->SolveRelaxation(relaxedSolution, relaxedValue, InitialCost);

        bool lastIteration = _solver->IsLastIteration();
        bool columnsAdded = PriceInColumns(relaxedSolution, relaxedValue, InitialCost, lastIteration);
        if (_solver->FixVariables(relaxedSolution, relaxedValue, InitialCost)) {
            ReviseLowerBoundAfterPricing(relaxedSolution, relaxedValue, InitialCost);
            columnsAdded = true;
        }
        bool validated = RecordValidatedBound(relaxedValue);

        primalFound = _solver->RunPrimalHeuristic(relaxedSolution, primalSolution, primalValue, InitialCost);
        UpdateBounds(relaxedValue, primalValue, primalSolution, primalFound);
        _solver->GenerateCuts(relaxedSolution); 
        _solver->UpdateSubgradient(relaxedSolution);

        shouldStop = ShouldStop(lastIteration, validated, columnsAdded);
    }

    // The stored LB may come from an iteration without pricing, which does not bound the whole problem.
    if (_hasUnvalidatedIteration)
        setDualBound(_bestValidLowerBound);

    _solver->Finalizacao();
    _outputStream << std::endl << PrintVariableVector(relaxedSolution) << std::endl;
    FinalStats();
}

void LagrangianManager::ReviseLowerBoundAfterPricing(VariableSet& relaxedSolution, float& relaxedValue, float initialCost) {
    if (relaxedValue > getLowerBound() / 2) {
        setDualBound(relaxedValue);
        return;
    }
    ResetLagrangianCosts();
    // The pricing was done with the previous multipliers: it does not validate the new relaxed value.
    _solver->InvalidatePricing();
    _solver->SolveRelaxation(relaxedSolution, relaxedValue, initialCost);
}

bool LagrangianManager::PriceInColumns(VariableSet& relaxedSolution, float& relaxedValue, float initialCost, bool force) {
    float newLowerBound;
    if (!_solver->ColumnGeneration(relaxedSolution, newLowerBound, initialCost, force))
        return false;
    relaxedValue = newLowerBound;
    ReviseLowerBoundAfterPricing(relaxedSolution, relaxedValue, initialCost);
    return true;
}

bool LagrangianManager::RecordValidatedBound(float relaxedValue) {
    bool validated = (getPricedOutVariablesCount() == 0) || _solver->PricedInCurrentIteration();
    if (!validated)
        _hasUnvalidatedIteration = true;
    else if (relaxedValue > _bestValidLowerBound)
        _bestValidLowerBound = relaxedValue;
    return validated;
}

bool LagrangianManager::ShouldStop(bool lastIteration, bool validated, bool columnsAdded) {
    // Called first: it also triggers the periodic restart.
    bool solverWantsToStop = _solver->CheckStopCondition();
    return lastIteration || (solverWantsToStop && validated && !columnsAdded) || IsFinalizationRequested();
}

// must be revisited
void LagrangianManager::SetVariableForBranch(Variable* v, short int value) {

    VariableIterator vIt,vBegin, vEnd, vBranch, vRecicle;
    bool sai;

    GetActiveVariablesRange(vBranch, vEnd);

    for (; vBranch != vEnd; vBranch++) {
        if (v->_name == (*vBranch)->_name)
            break;
    }

    if (vBranch == vEnd) return;

    //remove branch variable from Primal Solution 
    vIt = _incumbentSolution.begin();
    vEnd = _incumbentSolution.end();
    for (; vIt != vEnd; vIt++) {
        if ((*vBranch)->_name == (*vIt)->_name) {
            delete *vIt;
            _incumbentSolution.erase(vIt);
            break;
        }
    }

    if (value == 0) {
        FixVariable(vBranch);
    }
    else
    { 
        ConstraintIterator  cIt, cEnd, cBegin, cRecicle;

        AddBranchFixedToOne(v);

        //Delete logically all constraints from the choosen variable
        for ( (*vBranch)->GetConstraintRange(cIt, cEnd); cIt != cEnd; cIt++) {
            (*cIt)->LogicalDelete();
		}


        //Remove variables that were in logically deleted constraints 
        //Removal will include vBranch 
        vBegin = _variables.begin();
        vIt = _variables.end();
        sai = (vIt == vBegin);
        if (!sai) vIt--;
        while (!sai) {
            sai = (vIt == vBegin);

            cIt = (*vIt)->_constraints.begin();
            cEnd = (*vIt)->_constraints.end();
            for (; cIt != cEnd; cIt++) {
                if ((*cIt)->LogicalDeleted()) {
                    vRecicle = vIt;
                    if (!sai) vIt--;
                    RemoveVariable(vRecicle);
                    break;
                }
            }

            if (cIt == cEnd && !sai)
                    vIt--;
        }

        //delete fisically all logically deleted constraints
        GetConstraintRange(cBegin, cIt);
        sai = (cIt == cBegin);
        if (!sai) cIt--;
        while (!sai) {
            sai = (cIt == cBegin);
            if ((*cIt)->LogicalDeleted()) {
                cRecicle = cIt;
                if (!sai) cIt--;
                RemoveConstraint(cRecicle);
            }
            else if (!sai) cIt--;
        }

        GetNDConstraintRange(cBegin, cIt);
        sai = (cIt == cBegin);
        if (!sai) cIt--;
        while (!sai) {
            sai = (cIt == cBegin);
            if ((*cIt)->LogicalDeleted()) {
                cRecicle = cIt;
                if (!sai) cIt--;
                RemoveConstraint(cRecicle);
            }
            else if (!sai) cIt--;
        }

        //rebuild index so a new branch will work 

        for (unsigned int i = 0; i < _constraints.size(); i++) {
            _constraints[i]->_index = i;
        }
        for (unsigned int i = 0; i < _constraintsND.size(); i++) {
            _constraintsND[i]->_index = i;
        }

    }


}


void LagrangianManager::InsertConstraintND(Constraint *restricao) {
    _constraintsND.push_back(restricao);
    _countConstraintsND++;
}

void LagrangianManager::RemoveConstraintND(ConstraintIterator &it) {
    delete *it;
    _constraintsND.erase(it);
    _countConstraintsND--;
}

void LagrangianManager::GetNDConstraintRange(ConstraintIterator &begin, ConstraintIterator &end){
    begin = _constraintsND.begin();
    end    = _constraintsND.end();
}

Constraint * LagrangianManager::getConstraintND (int i) {
    return _constraintsND[i];
}

void LagrangianManager::PrintLagrangian() {
    unsigned int i = 0;
    int j;
    bool prim;
    Variable *var;
    j = 0;
    prim = true;
    for (i=0;i< _variables.size();i++) {
        var = _variables[i];
        if ( ! var->IsFixed() ) {
            j++;
            if ( (j % 12) == 0 )  _outputStream << std::endl;
            if ( ! prim )  _outputStream << " + ";
                prim = false;
            _outputStream << var->_lagrangianCost << " x" << _variables[i]->getName();
        }
    }
}


void LagrangianManager::ImprimeLP(FILE *saida) {
    std::string output = PrintLP();
    fwrite(output.c_str(), sizeof(char), output.size(), saida);
    fflush(saida);
}

void LagrangianManager::PrintLP(std::string filename) {
    std::ofstream file;
    file.open(filename);
    file << PrintLP();
    file.close();
}

std::string LagrangianManager::PrintLP() {
  
    std::stringstream work;

    unsigned int i = 0;
    int j;
    bool first;
    Variable* var;

	SortActiveVariables(CompareNames <Variable*>(), SortMode::PARALLEL_MERGE);

    work << "minimize" << std::endl;

    j = 0;
    first = true;
    for (i = 0; i < _variables.size(); i++) {
        var = _variables[i];
        if (!var->IsFixed()) {
            j++;
            if ((j % 12) == 0)
                work << std::endl;
            if (!first)
                work << " + ";
            first = false;
            work << std::fixed << std::setprecision(0) << var->getCost() << " x" << var->getName();
        }
    }
    work << std::endl << "subject to" << std::endl;


    Constraint* rest;
    VariableIterator it, itFim;

    for (i = 0; i < _constraintsND.size(); i++) {
        first = true;
        rest = _constraintsND[i];
        ((Constraint*)rest)->ConstraintIterators(it, itFim);
        j = 0;
        for (; it != itFim; it++) {
            var = (*it);
            if (!var->IsFixed()) {
                if (!first) 
                    work << " + ";
                first = false;
                work << "x" << var->getName();
                j++;
                if ((j % 12) == 0)
                    work << std::endl;
            }
        }
        work << " = " << std::fixed << std::setprecision(0) << rest->getRHS() << std::endl;

    }
    //***********
    std::vector < std::vector <int> > matrix;
    matrix.resize(_constraints.size());
    VariableIterator  vComeco, vFim;

    for (j = 0; j < (int)_variables.size(); j++) {
        var = _variables[j];
        if (!var->IsFixed()) {
            for (i = 0; (int)i < var->getCoveredConstraints(); i++) {
                matrix[var->_constraints[i]->_index].push_back(var->_name);
            }
        }
    }

    for (i = 0; i < _constraints.size(); i++) {
        first = true;
        for (j = 0; j < (int)matrix[i].size(); j++) {
            if (!first)
                work << " + ";
            first = false;
            work << "x" << matrix[i][j];
            if (((j + 1) % 12) == 0)
                work << std::endl;
        }
        work << " = 1" << std::endl;
    }
    //********

    for (i = 0; i < _cuts.size(); i++) {
        first = true;
        rest = _cuts[i];
        ((Constraint*)rest)->ConstraintIterators(it, itFim);
        j = 0;
        for (; it != itFim; it++) {
            var = (*it);
            if (!var->IsFixed()) {
                if (!first) 
                    work << " + ";
                first = false;
                work << "x" << var->getName();
                j++;
                if ((j % 12) == 0)
                    work << std::endl;
            }
        }
        work << " <= " << std::fixed << std::setprecision(0) << rest->getRHS() << std::endl;
    }
    work << "binary" << std::endl;
    j = 0;
    for (i = 0; i < _variables.size(); i++) {
        var = _variables[i];
        if (!var->IsFixed()) {
            j++;
            if ((j % 12) == 0)  
                work << std::endl;
            work << "x" << var->getName() << " ";
        }
    }
    work << "end" << std::endl;
    work << std::flush;
    return work.str();
}


void LagrangianManager::CleanUp() {
   
    if (getActiveVariablesCount() < 1000) return;
   
    if ( ( (float)_countFixedPartial/(float)_variableCount ) > _config->fixing.cleanupRatio) {
       CleanUpProblem();
        _variableCount -= _countFixedPartial;
        _countFixedPartial = 0;
    }
}

void LagrangianManager::CleanUpProblem() {

    Constraint *constraint;
    Variable *var;
    ConstraintIterator cIt, cItEnd, cItRecicle;
    VariableIterator vIt, vItFim, vItRecicle;
    bool finish;
   
    //Code commented since restriction dont store its variable anymore. Instead variables have pointers to its restrictions.
    /*
    GetNDConstraintRange(cIt,cItEnd);
    _countConstraintsND = _constraintsND.size();
    while ( cIt != cItEnd ) {
        constraint = *cIt;
        ((Constraint *)constraint)->ConstraintIterators(vIt,vItFim);
        finish = (vIt == vItFim);
        while ( ! finish ) {
            var = (*vIt);
	        if ( var->_isFixedToZero ) {
	            vItRecicle =vIt;
	            vIt++;
	            ((Constraint *)constraint)->RemoveVariable(vItRecicle);
	        }
            else 
	            vIt++;
            finish = (vIt == vItFim);
        }
        cIt++;
    }

    GetConstraintRange(cIt, cItEnd);
    _countConstraints = _constraints.size();
    while (cIt != cItEnd) {
        constraint = *cIt;
        ((Constraint*)constraint)->ConstraintIterators(vIt, vItFim);
        finish = (vIt == vItFim);
        while (!finish) {
            var = (*vIt);
            if (var->_isFixedToZero) {
                vItRecicle = vIt;
                vIt++;
                ((Constraint*)constraint)->RemoveVariable(vItRecicle);
            }
            else
                vIt++;
            finish = (vIt == vItFim);
        }
        cIt++;
    }   

    */

    // Cuts otherwise store their variables.
    GetCutsRange(cIt,cItEnd);
    while ( cIt != cItEnd ) {
        constraint = *cIt;
        ((Constraint *)constraint)->ConstraintIterators(vIt,vItFim);
        finish = (vIt == vItFim);
        if (!finish) vItFim--;
        while ( ! finish ) {
            finish = (vIt == vItFim);
            var = (*vItFim);
            if ( var->IsFixed() ) {
                vItRecicle = vItFim;
                if (!finish) vItFim--;
                ((Constraint *)constraint)->RemoveVariable(vItRecicle);
            }
            else if (!finish) vItFim--;
        }
        cIt++;      
    }

    VariableIterator v1, v2;
    finish = _variables.size() == 0;
   
	GetZeroFixedVariablesRange(v1, v2);
    v2--;
    while ( ! finish ) {
        finish = ( v1 == v2 );
        var = *v2;
        if ( var->IsFixed() ) {
            vItRecicle = v2;
            v2--;
            RemoveVariable(vItRecicle);
        }
        else 
            break;
    }
 

    GetCutsRange(cIt, cItEnd);
    finish = (cIt == cItEnd);
    if (!finish) cItEnd--;

    while ( ! finish ) { 
        finish = (cIt == cItEnd);
        constraint = *cItEnd;
        if ( ((Constraint *)constraint)->Degree() <= 3 ) {
            cItRecicle = cItEnd;
            if (!finish) cItEnd--;
            RemoveCut(cItRecicle);
        }
        else 
            if (!finish) cItEnd--;
    }  

    _outputStream << "CUTS after reduction: " << _cuts.size() << std::endl;
}

void LagrangianManager::Restart() {

    setLowerBound(static_cast<float>(_config->numerical.minusInfinity));
    ConstraintIterator cIt,cItEnd;  

    GetConstraintRange(cIt,cItEnd);
    for ( ; cIt != cItEnd; cIt++) {
        (*cIt)->setLagrangian(0);
    }

    GetCutsRange(cIt, cItEnd);
    for ( ; cIt != cItEnd; cIt++) {
        (*cIt)->setLagrangian(0);
    }

}

void LagrangianManager::FinalStats() {

    float LI = getLowerBound();
    float LS = getUpperBound();
    _outputStream << "Limite Superior: " << std::fixed << std::setprecision(0) << LS << std::endl;
    _outputStream << "Limite Inferior: " << std::fixed << std::setprecision(4) << LI << std::endl;
    _outputStream << std::defaultfloat;
    _outputStream << "Cortes Submetidos: " << _cutsFound << std::endl;
    _outputStream << "Cortes Inseridos:  " << _cutsInserted << std::endl;
    _outputStream << "Cortes Removidos:  " << _cutsRemoved << std::endl;
    _outputStream << "Cortes Finais:     " << static_cast<int>(_cuts.size()) << std::endl;

    if ( (LS-LI) < _config->lagrangian.stopGap) 
        _outputStream << "Optimality proved " << std::endl;
    else {
        _outputStream << "Optimality not proved " << std::endl;   
    }

    LagrangianRelaxation* relaxation = dynamic_cast<LagrangianRelaxation*>(_solver);
    if (relaxation != nullptr)
        relaxation->PrintFixingSummary(_outputStream);
}


void LagrangianManager::CheckConstraints(VariableSet& sol) {

    ConstraintIterator rest, fim, restLixo;
    VariableIterator vIt, vEnd;
    size_t i = 0;
    size_t size = _constraints.size() + _cuts.size();
    std::vector <bool> Check(size);

    float maxCost = sol[sol.size() - 1]->getLagrangianCost();

    for (GetConstraintRange(rest, fim), i = 0; rest != fim; rest++, i++) {
        Check[i] = true;
    }

    for (GetCutsRange(rest, fim); rest != fim; rest++, i++) {
        Check[i] = true;
        for ((*rest)->ConstraintIterators(vIt, vEnd); vIt != vEnd; vIt++) {
            Check[i] = Check[i] && (*vIt)->getLagrangianCost() >=  maxCost;
        }
    }
   
    for (GetActiveVariablesRange(vIt, vEnd) ; vIt != vEnd; vIt++) {
        if ((*vIt)->getLagrangianCost() < maxCost) {
            for ((*vIt)->GetConstraintRange(rest, fim); rest != fim; rest++) {
                Check[(*rest)->_index] = false;
            }
        }
    }

    for (i = 0; i < size; i++) {
        if (! Check[i])
            _outputStream << "Constraint: " << i <<  std::endl;
        
    }

}


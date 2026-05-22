#include "LagrangianManager.h"
#include "Solver.h"
#include <sstream>
#include <iomanip>
#include <fstream>

LagrangianManager::LagrangianManager(Configuration* config, Solver * solver, std::shared_ptr<ParallelSorter> sorter, Direction direction, size_t max_sort_depth, size_t estimated_variable_count):
    _solver(solver),
    _direction(direction),
    _countConstraints(0),
    _countConstraintsND(0),
    _cutsInserted(0),
    _cutsFound(0),
    _cutsRemoved(0),
    _countFixed(0),
    _countFixedPartial(0),
    _totalVariaveis(0),
    _config(config),
	_max_sort_depth(max_sort_depth),
    _sorter(sorter)
{   
    setLowerBound(_config->MINUS00);
    setUpperBound(_config->PLUS00);
    _variables.reserve(estimated_variable_count);
   
}

LagrangianManager::LagrangianManager(Configuration* config, std::shared_ptr<ParallelSorter> sorter)
    : LagrangianManager(config, nullptr, sorter, Direction::MINIMIZE, 4) {
}


LagrangianManager::LagrangianManager(LagrangianManager* m)
    : LagrangianManager(m->_config, m->_solver, m->_sorter, m->_direction, m->_max_sort_depth)
{
    _nonZeroCount = m->_nonZeroCount;
    _totalVariaveis = m->_totalVariaveis; // ajuste específico
}


LagrangianManager* LagrangianManager::CopyAndClean(LagrangianManager* m) {
    if (m == NULL) {
        m = new LagrangianManager(this);
    }
    else 
    {
        m->_upperBound           = _config->PLUS00;
        m->_lowerBound           = _config->MINUS00;
        m->_solver               = _solver;
        m->_direction            = _direction;
        m->_countConstraints     = 0;
        m->_countConstraintsND   = 0;
        m->_cutsInserted         = 0;
        m->_cutsFound            = 0;
        m->_cutsRemoved          = 0;
        m->_countFixed           = 0;
        m->_countFixedPartial    = 0;
        m->_totalVariaveis       = _totalVariaveis;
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

	m->_variables.reserve(getActiveVariablesCount());
    GetActiveVariablesRange(var, varFim);
    for (; var != varFim; var++) {

        //copy variable
        Variable* v = (*var)->CopyAndClean(NULL);
        m->InsertVariable(v);

        //insert in restrictions
        rest = (*var)->_constraints.begin();
        restFim = (*var)->_constraints.end();
        for (; rest != restFim; rest++)
            v->addConstraint(m->_constraints[(*rest)->_index]);

        //Insert the copied variable in best solution vector if it was in the source manager best solution.

        VariableIterator bestSolutionIt = _incumbentSolution.begin();
		m->_incumbentSolution.reserve(_incumbentSolution.size());
        for (; bestSolutionIt != _incumbentSolution.end(); bestSolutionIt++)
            if ((*bestSolutionIt)->_name == v->_name) {
                m->_incumbentSolution.push_back(v->CopyAndClean(NULL));
                break;
            }
    }

    //cuts are not copied

    m->setUpperBound(getUpperBound());
    m->_variables.InitAllActive();

    return m;
}

LagrangianManager::~LagrangianManager() {
    ReleaseRuntimeResources();
    for (Variable* var : _incumbentSolution) {
        delete var;
	}
}

void LagrangianManager::ReleaseRuntimeResources() {

    VariableIterator varIni, varFim, varLixo;
    ConstraintIterator proIni, proFim, proLixo;

    GetActiveVariablesRange(varIni, varFim);
    for (; varIni != varFim;) {
        varLixo = varIni;
        varIni++;
        delete *varLixo;
    }

    GetConstraintRange(proIni, proFim);
    for (; proIni != proFim;) {
        proLixo = proIni;
        proIni++;
        delete *proLixo;
    }

    GetNDConstraintRange(proIni, proFim);
    for (; proIni != proFim;) {
        proLixo = proIni;
        proIni++;
        delete* proLixo;
    }

    GetCutsRange(proIni, proFim);
    for (; proIni != proFim;) {
        proLixo = proIni;
        proIni++;
        delete* proLixo;
    }

    _variables.clear();
    std::vector<Constraint*>().swap(_constraints);
    std::vector<Constraint*>().swap(_constraintsND);
    std::vector<Constraint*>().swap(_cuts);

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
	setDualBound(_config->MINUS00);
}

void LagrangianManager::UpdateBounds(float valRelaxado, float valHeuristica, std::vector <Variable *> &solHeu, bool resHeuristica){

    float LI = getLowerBound();

    if ( _direction == Direction::MINIMIZE ) {   
        if ( valRelaxado > LI ) 
            setLowerBound(valRelaxado);
        if ( resHeuristica ) 
            if ( valHeuristica <= getUpperBound() ) {
	            setUpperBound(valHeuristica);
                StoreIncumbent(solHeu);
            }
    }
    else {
        if ( valRelaxado < getUpperBound() )  
            setUpperBound(valRelaxado);
        if ( resHeuristica ) 
            if ( valHeuristica >= LI ) {
    	        setLowerBound(valHeuristica);
                StoreIncumbent(solHeu);
            }
     }
}


void LagrangianManager::Solve(float InitialCost, float KnownBound ) { 
  
    bool shouldStop = false;
    bool columnsAdded = false;
    bool primalFound;
    VariableSet relaxedSolution;
    VariableSet primalSolution;
    float relaxedValue;
    float primalValue;
	float newLowerBound;
      
    _solver->setLagrangianManager(this);  
    _solver->Inicializacao();
    setPrimalBound(KnownBound);

    while ( ! shouldStop ) {
    
        CleanUp();
        CustomProcessing();
        _solver->SolveRelaxation(relaxedSolution, relaxedValue, InitialCost);
        _solver->FixVariables(relaxedSolution, relaxedValue, InitialCost);
        primalFound = _solver->RunPrimalHeuristic(relaxedSolution, primalSolution, primalValue, InitialCost);
        UpdateBounds(relaxedValue, primalValue, primalSolution, primalFound);
        _solver->GenerateCuts(relaxedSolution);
        
        _solver->UpdateSubgradient(relaxedSolution);
        shouldStop = _solver->CheckStopCondition();
        columnsAdded = _solver->ColumnGeneration(relaxedSolution, newLowerBound, InitialCost);
        if (columnsAdded) {
            if (newLowerBound > getLowerBound() /2 ) {
                setDualBound(newLowerBound);
			}
            else {
                ResetLagrangianCosts();
            }
        }
		shouldStop = shouldStop && !columnsAdded;  
    }

    _solver->Finalizacao();
    std::cout << std::endl << PrintVariableVector(relaxedSolution) << std::endl;
    FinalStats();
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

        //Delete logically all constraints from the choosen variable
        for ( (*vBranch)->GetConstraintRange(cIt, cEnd); cIt != cEnd; cIt++) {
            (*cIt)->LogicalDelete();
		}


        //Remove variables that were in logically deleted constraints 
        //Removal will include vBranch 
        GetActiveVariablesRange(vBegin, vIt);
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

		_variables.InitAllActive();

    }


}


void LagrangianManager::FixVariable(VariableIterator var) {
    _variables.MoveActiveToFixed(var);
    _countFixed++;
    _countFixedPartial++;
}

void LagrangianManager::UnfixVariable(VariableIterator var) {
    auto* v = *var;

    // Do nothing if variable is not fixed
    if (!v->IsFixed()) return;

    _variables.MoveFixedToActive(var);

    _countFixed--;
    _countFixedPartial--;
}

void LagrangianManager::PriceOutVariable(VariableIterator var) {
    _variables.MoveActiveToPricedOut(var);
}

void LagrangianManager::PriceInVariable(VariableIterator var) {
    auto* v = *var;

    // Do nothing if variable is not priced-out
    if (!v->IsPricedOut()) return;

    _variables.MovePricedOutToActive(var);
}

void LagrangianManager::MarkVariableForPriceIn(VariableIterator var) {
    (*var)->logicalPriceIn();
}
void LagrangianManager::MarkVariableForPriceOut(VariableIterator var) {
    (*var)->logicalPriceOut();
}

void LagrangianManager::CommitPriceIn() {

    auto count = _variables.CommitPriceIn(
        [](Variable* v) {
            return v->ShouldBeCommitted();
        }
    );

    std::cout << "Commited Price In Variables: " << count << std::endl;
}

void LagrangianManager::CommitPriceOut() {

    auto count = _variables.CommitPriceOut(
        [](Variable* v) {
            return v->ShouldBeCommitted();
        }
    );

    std::cout << "Commited Price Out Variables: " << count << std::endl;
}

void LagrangianManager::InsertVariable(Variable *var) {
    size_t i = _variables.size();
    size_t j = _variables.capacity();
    if ( i == j ) {
        i = static_cast<size_t>(2 * i);
        _variables.reserve(i);
    }
    _variables.push_back(var);
}

void LagrangianManager::InsertConstraint(Constraint *restricao) {
    _constraints.push_back(restricao);
    _countConstraints++;
}

void LagrangianManager::InsertConstraintND(Constraint *restricao) {
    _constraintsND.push_back(restricao);
    _countConstraintsND++;
}

// Use only with regular constraints 
// Dont use with cuts
void LagrangianManager::MarkConstraintForDeletion(Variable* var) {

    int set = 0;
    ConstraintIterator it = var->_constraints.begin();
    ConstraintIterator end = var->_constraints.end();

    for (; it != end; it++) {
        (*it)->LogicalDelete();
        set++;
    }
    _countConstraints = static_cast<int>(_constraints.size() - set);
    std::cout << "Restricoes Marcadas: " << set << std::endl;
}


void LagrangianManager::InsertCut(Constraint *constraint) {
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

void LagrangianManager::RemoveVariable(VariableIterator &it) {
      delete *it;
      _variables.erase(it);
}

void LagrangianManager::RemoveConstraint(ConstraintIterator &it) {
    delete *it;
    _constraints.erase(it);
    _countConstraints--;
}

void LagrangianManager::RemoveConstraintND(ConstraintIterator &it) {
    delete *it;
    _constraintsND.erase(it);
    _countConstraintsND--;
}

void LagrangianManager::RemoveCut(ConstraintIterator &it) {
    delete *it;
    _cuts.erase(it);
    _cutsRemoved++;
}

void LagrangianManager::GetActiveVariablesRange(VariableIterator& begin, VariableIterator& end   )
{
    auto range = _variables.ActiveRange();
    begin = range.first;
    end = range.second;
}
void LagrangianManager::GetZeroFixedVariablesRange(VariableIterator& begin, VariableIterator& end) {
    auto range = _variables.FixedRange();
    begin = range.first;
    end = range.second;
}

void LagrangianManager::GetPricedOutVariablesRange(VariableIterator& begin, VariableIterator& end) {
    auto range = _variables.PricedOutRange();
    begin = range.first;
    end = range.second;
}

void LagrangianManager::GetConstraintRange(ConstraintIterator &begin, ConstraintIterator &end){
    begin = _constraints.begin();
    end    = _constraints.end();
}

void LagrangianManager::GetNDConstraintRange(ConstraintIterator &begin, ConstraintIterator &end){
    begin = _constraintsND.begin();
    end    = _constraintsND.end();
}

void LagrangianManager::GetCutsRange(ConstraintIterator &begin, ConstraintIterator &end){
    begin = _cuts.begin();
    end    = _cuts.end();
}

Constraint * LagrangianManager::getConstraint (int i) {
    return _constraints[i];
}

Constraint * LagrangianManager::getConstraintND (int i) {
    return _constraintsND[i];
}

Constraint * LagrangianManager::getCut (int i) {
    return _cuts[i];
}

void LagrangianManager::CoveredConstraints(Variable *var, std::vector <Constraint *> &linhas) {

    ConstraintIterator rest,fim;

    linhas.erase(linhas.begin(),linhas.end());
    GetConstraintRange(rest,fim); 

    for (; rest != fim; rest++) {
        if ( (*rest)->getCoefficient(var) != 0 ) 
            linhas.push_back( (*rest) );
    }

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
            if ( (j % 12) == 0 )  std::cout << std::endl;
            if ( ! prim )  std::cout << " + ";
                prim = false;
            std::cout << var->_lagrangianCost << " x" << _variables[i]->getName();
        }
    }
}


void LagrangianManager::ImprimeLP(FILE *saida) {
    unsigned int i = 0;
    int j;
    bool prim;
    Variable *var;
    SortActiveVariables( CompareNames <Variable *> () , SortMode::PARALLEL_MERGE );   
   
    fprintf(saida,"minimize\n");

    j = 0;
    prim = true;
    for (i=0;i < _variables.size() ;i++) {
        var = _variables[i];
        if ( ! var->IsFixed() ) {
            j++;
            if ( (j % 12) == 0 )  
                fprintf(saida,"\n");
            if ( ! prim )  
                fprintf(saida," + ");
            prim = false;
            fprintf(saida,"%1.0f x%d",var->getCost(),var->getName());
        }
    }
    fprintf(saida,"\nsubject to\n");    
    Constraint * rest;
    VariableIterator it,itFim;

    for (i=0; i < _constraintsND.size(); i++) {
        prim = true;
        rest = _constraintsND[i];
        ((Constraint *)rest)->ConstraintIterators(it,itFim);
        j = 0;
        for ( ; it != itFim ; it++ ) {
            var = (*it);
            if ( ! var->IsFixed() )  {
	            if ( ! prim ) fprintf(saida," + "); 
	            prim = false; 
	            fprintf(saida,"x%d",var->_name);
	            j++;
	            if ( (j%12) == 0 ) fprintf(saida,"\n");
            }
       }
       fprintf(saida," = %2.2f\n",rest->getRHS()); 
    }
   //***********
    std::vector < std::vector <int> > matriz;
    matriz.resize(_constraints.size());
    VariableIterator  vComeco, vFim;

    for (j=0; j < (int)_variables.size() ;j++) {
        var = _variables[j];   
        if ( ! var->IsFixed() ) {
	        for (i = 0; (int) i < var->getCoveredConstraints(); i++) {
	            matriz[var->_constraints[i]->_index].push_back(var->_name);
	        }
        }
    }

    for (i=0; i < _constraints.size(); i++) {
        prim = true;
        for ( j=0; j < (int)matriz[i].size() ; j++ ) {
	        if ( ! prim ) fprintf(saida," + "); 
	        prim = false; 
	        fprintf(saida,"x%d", matriz[i][j] );
	        if ( ((j+1)%12) == 0 ) fprintf(saida,"\n");
        }
        fprintf(saida," = 1\n"); 
    }
   //********

    for (i=0; i < _cuts.size(); i++) {
        prim = true;
        rest = _cuts[i];
        ((Constraint *)rest)->ConstraintIterators(it,itFim);
        j = 0;
        for ( ; it != itFim ; it++ ) {
	        var = (*it);
	        if ( ! var->IsFixed() )  {
	            if ( ! prim ) fprintf(saida," + "); 
	            prim = false; 
	            fprintf(saida,"x%d",var->_name);
	            j++;
	            if ( (j%12) == 0 ) fprintf(saida,"\n");
	        }
        }
        fprintf(saida," <= %1.0f\n",rest->getRHS());
    }
    fprintf(saida,"binary\n");
    j = 0;
    for (i=0;i< _variables.size();i++) {
        var = _variables[i];
        if ( ! var->IsFixed() ) {
            j++;
            if ( (j % 12) == 0 )  fprintf(saida,"\n");
            fprintf(saida,"x%d ",var->getName());
        }
    }
    fprintf(saida,"end\n");
    fflush(saida);
}

std::string LagrangianManager::PrintVariableVector(VariableSet s) {
    std::stringstream work;

    VariableIterator vIt = s.begin();
    for (; vIt != s.end(); vIt++) {
        work << "x" << (*vIt)->getName() << " : " << (*vIt)->getCost() << " : " << (*vIt)->getLagrangianCost() <<  std::endl;
    }
    return work.str();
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
   
    if ( ( (float)_countFixedPartial/(float)_totalVariaveis ) > _config->CLEANFACTOR) {
       CleanUpProblem();
        _totalVariaveis -= _countFixedPartial;
        _countFixedPartial = 0;
    }
}

void LagrangianManager::CleanupDeletedConstraints() {
    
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
 
    _variables.InitAllActive();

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

    std::cout << "CUTS after reduction: " << _cuts.size() << std::endl;
}

void LagrangianManager::Restart() {

    setLowerBound(_config->MINUS00);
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
    printf("Limite Superior: %3.0f\n",LS);
    printf("Limite Inferior: %3.4f\n",LI);
    printf("Cortes Submetidos: %d\n", _cutsFound);
    printf("Cortes Inseridos:  %d\n", _cutsInserted);
    printf("Cortes Removidos:  %d\n", _cutsRemoved);
    printf("Cortes Finais:     %d\n", static_cast<int>(_cuts.size()));

    if ( (LS-LI) < _config->STOP_GAP) 
        printf("Optimality proved \n");
    else {
        printf("Optimality not proved \n");    

        //std::string file = DefaultFilePrefix() + ".lp";
        //FILE *saida = fopen(file.c_str(),"w");
        //ImprimeLP(saida);
        //fclose(saida);

    }

}

void LagrangianManager::StoreIncumbent(VariableSet &sol) {

    VariableIterator It;
    
    for (It = _incumbentSolution.begin(); It != _incumbentSolution.end(); It++)
        delete* It;

    _incumbentSolution.erase(_incumbentSolution.begin(), _incumbentSolution.end());

    for (It = sol.begin(); It != sol.end(); It++)
        _incumbentSolution.push_back((*It)->CopyAndClean(NULL));

}

void LagrangianManager::AddToIncumbent(Variable *var) {
    _incumbentSolution.push_back(var->CopyAndClean(NULL));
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
            std::cout << "Constraint: " << i <<  std::endl;
        
    }

}
void LagrangianManager::TestVariableVector(){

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
            std::cout << std::endl << "Achei uma variável errada na zona de ativas: ";
            std::cout << (*vIt)->IsFixed() << " - " << (*vIt)->IsPricedOut();
            return;
        }
        active++;
    }

    int fixed = 0;
    for (GetZeroFixedVariablesRange(vIt, vEnd); vIt != vEnd; vIt++) {
        if (!(*vIt)->IsFixed() || (*vIt)->IsPricedOut()) {
            std::cout << std::endl << "Achei uma variável errada na zona de fixas" << std::endl;
            std::cout << (*vIt)->IsFixed() << " - " << (*vIt)->IsPricedOut() ;
            return;
        }
        fixed++;
    }

    int pricedout = 0;
    for (GetPricedOutVariablesRange(vIt, vEnd); vIt != vEnd; vIt++) {
        if ((*vIt)->IsFixed() || !(*vIt)->IsPricedOut()) {
            std::cout << std::endl << "Achei uma variável errada na zona de priced out" << std::endl;
            std::cout << (*vIt)->IsFixed() << " - " << (*vIt)->IsPricedOut();
            return;
        }
        pricedout++;
    }
    std::cout << std::endl << "vector ok. Active: " << active << " Fixed: " << fixed << " PricedOut: " << pricedout << std::endl;
}


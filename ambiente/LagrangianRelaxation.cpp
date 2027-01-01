#include "LagrangianRelaxation.h"
#include "LagrangianManager.h"
#include "Constraint.h"
#include "Graph.h"
#include "MILP/ResidualMILPBuilder.h"

#include <stdio.h>
#include <algorithm>
#include <cassert>
#include <stdexcept>

/************ Comeco da LagrangianRelaxation *********************/

LagrangianRelaxation::LagrangianRelaxation(Configuration *config):
  Solver(config)
{
    _alfa = (float)config->lagrangian.initialAlpha;
    _lambda = static_cast<float>(config->lagrangian.lambda);
    _naoMudouLI = 0;
    _ultimoLI = static_cast<float>(config->numerical.minusInfinity);
    _ultimoLIHeuristica = _ultimoLI;
    _fracionario = 0;
    _reStart = false;
    _somaMultiplicadores = 0;
    _valorFracionario = 0;
}


LagrangianRelaxation::~LagrangianRelaxation() 
{
}

void LagrangianRelaxation::SetManager(Manager* manager) {
    Solver::SetManager(manager);
    _lagrangianManager = dynamic_cast<LagrangianManager*>(manager);
    if (manager != nullptr && _lagrangianManager == nullptr)
        throw std::invalid_argument("LagrangianRelaxation requires a LagrangianManager");
}


void LagrangianRelaxation::Inicializacao() {
  Solver::Inicializacao();
  _heuristicConstraintMask.resize(_manager->_constraints.size(), false);
}



/*************** Node solve ******************/

void LagrangianRelaxation::Solve(float initialCost, float knownBound) {

    PROFILE("TOTAL", "Solve");

    bool shouldStop = false;
    bool primalFound;
    VariableSet relaxedSolution;
    VariableSet primalSolution;
    float relaxedValue;
    float primalValue;

    Inicializacao();
    _manager->setPrimalBound(knownBound);
    _bestValidLowerBound = static_cast<float>(_config->numerical.minusInfinity);
    _hasUnvalidatedIteration = false;

    while ( ! shouldStop ) {
        _manager->GetTrace().SetIteration(_iteracoes);
        _lagrangianManager->CleanUp();
        _lagrangianManager->CustomProcessing();
        SolveRelaxation(relaxedSolution, relaxedValue, initialCost);

        bool lastIteration = IsLastIteration();
        bool columnsAdded = PriceInColumns(relaxedSolution, relaxedValue, initialCost, lastIteration);
        if (FixVariables(relaxedSolution, relaxedValue, initialCost)) {
            ReviseLowerBoundAfterPricing(relaxedSolution, relaxedValue, initialCost);
            columnsAdded = true;
        }
        bool validated = RecordValidatedBound(relaxedValue);

        primalFound = RunPrimalHeuristic(relaxedSolution, primalSolution, primalValue, initialCost);
        _lagrangianManager->UpdateBounds(relaxedValue, primalValue, primalSolution, primalFound);
        GenerateCuts(relaxedSolution);
        UpdateSubgradient(relaxedSolution);

        shouldStop = ShouldStop(lastIteration, validated, columnsAdded);
    }

    // The stored LB may come from an iteration without pricing, which does not bound the whole problem.
    if (_hasUnvalidatedIteration)
        _manager->setDualBound(_bestValidLowerBound);

    if (_config->milp.callStrategy == MILPCallStrategy::NODE_END && CanCallMILP())
        SolveResidualMILP(initialCost);

    Finalizacao();
    _manager->GetTrace().Variables("rs", relaxedSolution);
    TraceStats();
    _manager->RefreshIncumbentLagrangianCosts();
    _manager->GetTrace().Variables("is", _manager->GetIncumbentSolution());
}

bool LagrangianRelaxation::CanCallMILP() {
    return _config->milp.enabled
        && !_manager->OptimalFound()
        && !_manager->IsFinalizationRequested()
        && _manager->getActiveVariablesCount() + _manager->getPricedOutVariablesCount() <= _config->milp.maxVariables
        && _manager->_constraints.size() + _lagrangianManager->_constraintsND.size() <= static_cast<size_t>(_config->milp.maxConstraints);
}

void LagrangianRelaxation::SolveResidualMILP(float initialCost) {
    ResidualMILPBuilder builder(_lagrangianManager);
    size_t constraintCount = _manager->_constraints.size() + _lagrangianManager->_constraintsND.size();
    MILPModel model = builder.Build(initialCost, _config->milp.includeCuts, _config->milp.maxConstraints);
    MILPResult result = GetThreadMILPSolver(_config->milp.solver)->Solve(model, _config->milp.timeLimit);

    NodeTrace& trace = _manager->GetTrace();
    trace.MILP(model.objective.size(), constraintCount, model.rows.size() - constraintCount, result);
    if (result.status == MILPStatus::FAILED) {
        trace.Message("MILP failed: " + result.message);
        return;
    }

    if (result.solutions > 0 && result.value < _manager->getUpperBound()) {
        std::vector<Variable*> solution;
        builder.ExtractSolution(result, solution);
        _lagrangianManager->UpdateBounds(_manager->getLowerBound(), static_cast<float>(result.value), solution, true);
    }

    // Fixing keeps only what can improve the UB, so an infeasible residual proves the UB for this node.
    if (result.status == MILPStatus::INFEASIBLE)
        _manager->setLowerBound(_manager->getUpperBound());
    else if (result.hasBound && result.bound > _manager->getLowerBound())
        _manager->setLowerBound(static_cast<float>(result.bound));
}

void LagrangianRelaxation::ReviseLowerBoundAfterPricing(VariableSet& relaxedSolution, float& relaxedValue, float initialCost) {
    if (relaxedValue > _manager->getLowerBound() / 2) {
        _manager->setDualBound(relaxedValue);
        return;
    }
    _lagrangianManager->ResetLagrangianCosts();
    _manager->GetTrace().MultipliersReset();
    // The pricing was done with the previous multipliers: it does not validate the new relaxed value.
    InvalidatePricing();
    SolveRelaxation(relaxedSolution, relaxedValue, initialCost);
}

bool LagrangianRelaxation::PriceInColumns(VariableSet& relaxedSolution, float& relaxedValue, float initialCost, bool force) {
    float newLowerBound;
    if (!ColumnGeneration(relaxedSolution, newLowerBound, initialCost, force))
        return false;
    relaxedValue = newLowerBound;
    ReviseLowerBoundAfterPricing(relaxedSolution, relaxedValue, initialCost);
    return true;
}

bool LagrangianRelaxation::RecordValidatedBound(float relaxedValue) {
    bool validated = (_manager->getPricedOutVariablesCount() == 0) || PricedInCurrentIteration();
    if (!validated)
        _hasUnvalidatedIteration = true;
    else if (relaxedValue > _bestValidLowerBound)
        _bestValidLowerBound = relaxedValue;
    return validated;
}

bool LagrangianRelaxation::ShouldStop(bool lastIteration, bool validated, bool columnsAdded) {
    // Called first: it also triggers the periodic restart.
    bool solverWantsToStop = CheckStopCondition();
    return lastIteration || (solverWantsToStop && validated && !columnsAdded) || _manager->IsFinalizationRequested();
}

void LagrangianRelaxation::TraceStats() {
    float LI = _manager->getLowerBound();
    float LS = _manager->getUpperBound();
    bool optimal = (LS - LI) < _config->lagrangian.stopGap;

    _manager->GetTrace().NodeSolverStats(_iteracoes, LS, LI, optimal, _manager->_cutsFound, _manager->_cutsInserted,
        _manager->_cutsRemoved, static_cast<int>(_manager->_cuts.size()), _fixingValueGatePasses, _fixingGapGatePasses,
        _maxFixedRatio, TotalRunTime(), TotalCpuTime());
}

/*************** SolveRelaxation ******************/



void LagrangianRelaxation::ComputeLagrangianCosts(float & multiplierSum) {

    ConstraintIterator pComeco, pFim;
    VariableIterator   rComeco, rFim;
    VariableIterator   vComeco, vFim;

  /*
  // Inicializa o custo lagrangiano de cada variavel com seu custo na FO
  for ( _manager->GetActiveVariablesRange(vComeco, vFim); vComeco != vFim; vComeco++ ) 
     (*vComeco)->initializeLagrangianCost();

  soma = 0;  // Soma dos multiplicadores lagrangianos

  
  // Calcula os novos custo lagrangianos de cada variavel
  // Percorre todas as restricoes, e para cada uma percorre todas suas variaveis
  for ( _manager->GetConstraintRange(pComeco, pFim) ; pComeco != pFim ; pComeco++) {
    Constraint *rest = (Constraint *) (*pComeco);
    float multiplicador = rest->getLagrangian();
    if ( ! rest->_fixa ) {
       soma += multiplicador * rest->getRHS();
       for ( rest->ConstraintIterators(rComeco, rFim); rComeco != rFim; rComeco++) {
	  Variable *var = (*rComeco);
	  //float coef = 1.0;
	  //var->_lagrangianCost -= coef*multiplicador;
	  var->_lagrangianCost -= multiplicador;
       }
    }
  }
  */

    multiplierSum = 0;  // Soma dos multiplicadores lagrangianos
    for ( _manager->GetConstraintRange(pComeco, pFim) ; pComeco != pFim ; pComeco++)  
        multiplierSum += (*pComeco)->_lagrangian * (*pComeco)->getRHS();

	//Compute reduced costs of active variables
    ComputeReducedCosts(true);

	//Add reduced costs related to cuts valids for the current iteration
    for ( _manager->GetCutsRange(pComeco, pFim) ; pComeco != pFim ; pComeco++) {  
        Constraint *rest = (Constraint *) (*pComeco);
        float multiplicador = rest->getLagrangian();
        multiplierSum += multiplicador * rest->getRHS();
        for ( rest->ConstraintIterators(rComeco, rFim); rComeco != rFim; rComeco++) {  
	        ((Variable *)(*rComeco))->_lagrangianCost -= multiplicador;        //Está assumindo que o coeficiente da restrição é 1
        }
    }

    _somaMultiplicadores = multiplierSum;
}

// generic relaxation without any non dualized constraint
void LagrangianRelaxation::SolveRelaxation(VariableSet& sol, float& valor, float InitialCost) {

	PROFILE("GLOBAL", "SolveRelaxation");
    ComputeLagrangianCosts(valor);
    valor += InitialCost;
    sol.erase(sol.begin(), sol.end());

    // Only the relaxed solution is sorted; the rest of the active variables stays unsorted.
    size_t solutionSize = _manager->PartitionAndSortActiveVariables(NonPositiveLagrangian(),
        CompareLagrangian<Variable*>(), SortMode::PARALLEL_MERGE);

    VariableIterator vIt, vEnd;
    _manager->GetActiveVariablesRange(vIt, vEnd);
    sol.reserve(solutionSize);
    for (size_t i = 0; i < solutionSize; i++, vIt++) {
        sol.push_back(*vIt);
        valor += (*vIt)->_lagrangianCost;
    }
}

// Reduced-cost fixing for a separable relaxation: a variable with non-negative Lagrangian cost
// is fixed to zero when forcing it into the solution would push the bound past the incumbent.
bool LagrangianRelaxation::FixVariables(VariableSet& relaxedSolution, float& relaxedValue, float initialCost) {

	float LB = _manager->getLowerBound();
	float UB = _manager->getUpperBound();

	TraceIterationStatus(relaxedValue, initialCost);

	if (relaxedValue < LB)
		return false;
	_fixingValueGatePasses++;
	if ((LB / UB) < _config->fixing.activationGapRatio)
		return false;
	_fixingGapGatePasses++;

	PROFILE("GLOBAL", "FixVariables");

	// The test below needs the bound of the whole problem, not only of the active variables. When pricing
	// already ran in this iteration the value holds for it, and a second pass with the same multipliers finds nothing.
	float wholeValue;
	bool columnsAdded = false;
	if (!PricedInCurrentIteration())
		columnsAdded = ColumnGeneration(relaxedSolution, wholeValue, initialCost, true);
	if (columnsAdded)
		relaxedValue = wholeValue;

	float threshold = UB - static_cast<float>(_config->lagrangian.stopGap);
	if (relaxedValue > threshold) {
		_manager->GetTrace().FixingStopped();
		return columnsAdded;
	}

	int fixedCount = 0;
	size_t consideredCount = _manager->getActiveVariablesCount() + _manager->getPricedOutVariablesCount();

	// Only marked here: committing in batch keeps the order of the remaining active variables.
	VariableIterator vIt, vEnd;
	_manager->GetActiveVariablesRange(vIt, vEnd);
	for (; vIt != vEnd; vIt++) {
		float cost = (*vIt)->getLagrangianCost();
		if (cost >= 0 && relaxedValue + cost > threshold) {
			_manager->MarkVariableForFixing(vIt);
			fixedCount++;
		}
	}
	_manager->CommitFixing();

	// Forwards: FixVariable swaps the element with the first priced-out one, which was already tested.
	_manager->GetPricedOutVariablesRange(vIt, vEnd);
	for (; vIt != vEnd; vIt++) {
		float cost = (*vIt)->getLagrangianCost();
		if (cost >= 0 && relaxedValue + cost > threshold) {
			_manager->FixVariable(vIt);
			fixedCount++;
		}
	}

	RecordFixing(fixedCount, consideredCount);
	return columnsAdded;
}

void LagrangianRelaxation::TraceIterationStatus(float relaxedValue, float initialCost) {
	_manager->GetTrace().IterationValues(_manager->getUpperBound(), _manager->getLowerBound(),
		_somaMultiplicadores + initialCost, relaxedValue, _alfa, _manager->_countFixed,
		static_cast<int>(_manager->getActiveVariablesCount()), _manager->_variables.size());
}

// Traces how many of the considered variables were fixed in this call and keeps the largest ratio.
void LagrangianRelaxation::RecordFixing(int fixedCount, size_t consideredCount) {
	if (fixedCount > 0) {
		float fixedRatio = static_cast<float>(fixedCount) / static_cast<float>(consideredCount);
		if (fixedRatio > _maxFixedRatio)
			_maxFixedRatio = fixedRatio;
	}
	_manager->GetTrace().Fixing(fixedCount, consideredCount);
}



void LagrangianRelaxation::UpdateSubgradient(VariableSet &sol){ 

	PROFILE("GLOBAL", "UpdateSubgradient");

    int i = 0;
    int var;
    ConstraintIterator rest,fim, restLixo;
    float LI = _manager->getLowerBound();
    float LS = _manager->getUpperBound();
    float tw;
    int solSize = static_cast<int>(sol.size());

    int tamanho = static_cast<int>(_manager->_constraints.size() + _manager->_cuts.size());
    _manager->GetTrace().Cuts(_manager->_cuts.size());
    std::vector <float> Gw(tamanho);
    float moduloGw = 0;

    _iteracoes++;

    _manager->GetConstraintRange(rest,fim);
    for (i=0; rest != fim; rest++ ) {
        Gw[i] = (*rest)->getRHS();
        i++;
    }
    for (var=0 ; var < solSize; var++) {
        for ( i=0; i < sol[var]->getCoveredConstraints(); i++) 
            Gw[ (sol[var]->_constraints[i])->_index ] -= 1; // Está cravado em 1 supondo que os indices das variáveis sempre são 1
    }
    _manager->GetConstraintRange(rest,fim);
    for (i=0; rest != fim; rest++ ) {
        moduloGw += Gw[i] * Gw[i]; 
        i++;
    }

    // Trocar o getCoefficient pelo retintercessao , ver se o corte esta ordenado
    _manager->GetCutsRange(rest,fim);
    for (; rest != fim; rest++ ){
        Gw[i] = (*rest)->getRHS();
        for (var=0; var < solSize; var++)
            Gw[i] -= (*rest)->getCoefficient(sol[var]);
        if ( _fracionario != 0 ) 
            Gw[i] -= (*rest)->getCoefficient(_fracionario) * _valorFracionario;
        moduloGw += Gw[i] * Gw[i];
        i++;
    }

    /**** Tests to guide the subgradient step ****/

    if ( _ultimoLI == LI ) 
        _naoMudouLI++;
    else {
        _naoMudouLI = 0;
        _ultimoLI = LI;
    }
  
    if ( _naoMudouLI == _config->lagrangian.changeAlphaIterations ) {   
        _alfa = _lambda * _alfa;
        _naoMudouLI = 0;
    }

  
    float razao = LI/LS;
    if ( (razao > 0.8) || (razao < -0.8) )
        tw = _alfa*( ( (float)1.02 * LS) - LI );
    else {
        tw = _alfa * LI * (float) 0.2;
        if ( tw < 0 ) tw = -1*tw;
        if (tw == 0) tw = 10;
    }
    /**** Tests to guide the subgradient step ****/

    i = 0;
    _manager->GetConstraintRange(rest,fim);
    for (; rest != fim; rest++ ){
        float ml = (*rest)->_lagrangian;
        (*rest)->setLagrangian( ml + tw*Gw[i]/moduloGw );
        i++;
    }  
  
    _manager->GetCutsRange(rest,fim);
    bool sai = (fim == rest);
    if ( !sai ) fim--;
    i = tamanho - 1;
    while ( ! sai ) {
        sai = ( fim == rest );
        float ml = (*fim)->_lagrangian;
        (*fim)->setLagrangian( ml + tw*Gw[i]/moduloGw);
        i--;
        if ( (*fim)->_lagrangian == 0 ) {
            restLixo = fim;
            if (!sai) fim --;
            _manager->RemoveCut(restLixo);
        }
        else if ( !sai ) fim--;
    }

}

/********************************************************/
/* Comeco da heuristica para obtencao de solucao viavel */
/********************************************************/

bool LagrangianRelaxation::TemIntercessao(VariableSet& solHeu, Variable* var) {

    ConstraintIterator begin, end;
    var->GetConstraintRange(begin, end);
    for (; begin != end; begin++) {
        if (_heuristicConstraintMask[(*begin)->_index]) {
            return true;
        }
    }
    return false;
}


void LagrangianRelaxation::InicializacoesHeuristica(VariableSet& solHeu) {

    ConstraintIterator rest, restFim;
    _lagrangianManager->GetNDConstraintRange(rest, restFim);
    for (; rest != restFim; rest++)
        (*rest)->Uncover();
	ClearHeuristicSolution(solHeu);
	
}

void LagrangianRelaxation::AddToHeuristicSolution(VariableSet& solution, Variable* var) {
    solution.push_back(var);
	ConstraintIterator begin, end;
	var->GetConstraintRange(begin, end);
    for (; begin != end; begin++)
		_heuristicConstraintMask[(*begin)->_index] = true;
}

void LagrangianRelaxation::ClearHeuristicSolution(VariableSet& solution) {
	solution.erase(solution.begin(), solution.end());
    std::fill(_heuristicConstraintMask.begin(), _heuristicConstraintMask.end(), false);
}

bool LagrangianRelaxation::RunPrimalHeuristic(VariableSet &solRel, VariableSet &solHeu, float &valor, float InitialCost) {
  
	PROFILE("GLOBAL", "RunPrimalHeuristic");
 
    float LI = _manager->getLowerBound();
    float LS = _manager->getUpperBound();
    _ultimoLIHeuristica = LI;

    Variable *var;
    bool particao = false;
    bool impossivel = false;
    int descobertas = _manager->_countConstraints;

    InicializacoesHeuristica(solHeu);
    valor = InitialCost;

    VariableIterator begin, It, end;
    _manager->GetActiveVariablesRange(It,end);
    while ( ( !particao ) && ( !impossivel ) ) {
        if (valor > LS) {
            _manager->GetActiveVariablesRange(begin, end);
            _manager->GetTrace().Heuristic(descobertas, valor, static_cast<long>(std::distance(begin, It)));
            return particao;
        }
        var = *It;
        if ( var->IsActive() ) {
            if ( ! TemIntercessao(solHeu,var) ) {
	            AddToHeuristicSolution(solHeu, var);
	            valor += var->getCost();
	            descobertas -= var->getCoveredConstraints();
	        }	
        }

        It++; 
        particao = (descobertas == 0);
        impossivel = (It == end) && ! particao;
    }

    _manager->GetActiveVariablesRange(begin, end);

    _manager->GetTrace().Heuristic(descobertas, valor, static_cast<long>(std::distance(begin, It)));

    return particao;

}


void LagrangianRelaxation::GenerateCuts(VariableSet &solRel) {

    if (!_config->cuts.enabled) return;

	PROFILE("GLOBAL", "GenerateCuts");

    int i,j;
    int tamanho = (int) solRel.size();
    if (tamanho == 0)
        return;

    Graph g(tamanho);

    for (i=0; i< tamanho ; i++)
        g.InsertNode(solRel[i]);

    //g.PrintNodes();
    for (i=0; i < tamanho - 1 ; i++ ) {
        for (j=i+1; j < tamanho ; j++)
            if ( solRel[i]->Intersect(solRel[j]) ) {
                g.InsertEdge(solRel[i],solRel[j]);
                //_manager->GetOutputStream() << "Interceptou: " << solRel[i]->getName() << " - " << solRel[j]->getName() << std::endl;
            }
    }
    //g.Imprime();
    g.FindCliques(_manager);
    g.FindOddHoles(_manager);
}

bool LagrangianRelaxation::Price(VariableSet& relaxed) {

    if (! _manager->OptimalFound()) return false;

    VariableIterator vIt = relaxed.begin();
    VariableIterator vEnd = relaxed.end();
    float max = static_cast<float>(_config->numerical.minusInfinity);

    for (; vIt != vEnd; vIt++) {
        if ((*vIt)->_lagrangianCost > max)
            max = (*vIt)->_lagrangianCost;
    }

    _manager->GetActiveVariablesRange(vIt, vEnd);

    int count = 0;
    for (; vIt != vEnd; vIt++) {
        if ((*vIt)->getLagrangianCost() < max && (*vIt)->IsPricedOut()) {
            _manager->GetTrace().PricedIn((*vIt)->getName(), (*vIt)->getCost(), (*vIt)->getLagrangianCost());
            _manager->PriceInVariable(vIt);
            count++;
        }
    }
    _manager->GetTrace().Message("Pricing Variables Included: " + std::to_string(count));
    return true;
 }

// implementing here.... decide later if have to move to son class of LagrangianRelaxation

void LagrangianRelaxation::ComputeReducedCosts(bool onlyActiveVariables) {

	VariableIterator vFirst, vLast, vDummy;
    
    if (onlyActiveVariables) {
        _manager->GetActiveVariablesRange(vFirst, vLast);
        for (; vFirst != vLast;) {
            Variable* var = (*vFirst);
            var->initializeLagrangianCost();
            for (int i = 0; i < var->getCoveredConstraints(); i++) {
                var->_lagrangianCost -= var->_constraints[i]->_lagrangian;   //Está assumindo que o coeficiente da restrição é 1
            }
            vFirst++;
        }
    }
    else {
        //assume the two set are contiguous.
        _manager->GetZeroFixedVariablesRange(vFirst, vDummy);
        _manager->GetPricedOutVariablesRange(vDummy, vLast);
        for (; vFirst != vLast;) {
            Variable* var = (*vFirst);
            var->initializeLagrangianCost();
            for (int i = 0; i < var->getCoveredConstraints(); i++) {
                var->_lagrangianCost -= var->_constraints[i]->_lagrangian;   //Está assumindo que o coeficiente da restrição é 1
            }
            vFirst++;
        }
	}
};

bool LagrangianRelaxation::PricingTrigger() {

    // only to test, decide later the best trigger for pricing
	return (_config->columnGeneration.pricingFrequency > 0) &&
        ((_iteracoes + 1) % _config->columnGeneration.pricingFrequency == 0); 
}

bool LagrangianRelaxation::ColumnGeneration(VariableSet& relaxed, float& newLowerBound, float InitialCost, bool force) {
	bool isAnyVariablePricedIn = false;

    if (force || PricingTrigger() || _manager->OptimalFound()) {
		_lastPricingIteration = _iteracoes;
		PROFILE("GLOBAL", "ColumnGeneration");
		// Compute reduced costs for remaining variables. Assuming that active variables are already updated in the SolveRelaxation step.
		ComputeReducedCosts(false);
		
        VariableIterator vFirst, vLast;
        _manager->GetPricedOutVariablesRange(vFirst, vLast);
		if (std::distance(vFirst, vLast) == 0) return false;

        float relaxedCostSum = 0.0f;
        for (Variable* var : relaxed)
            relaxedCostSum += var->getCost();
        float averageCost = relaxed.empty() ? 0.0f : relaxedCostSum / relaxed.size();
        float entryLimit = static_cast<float>(_config->columnGeneration.priceInMarginRatio) * averageCost;
        NodeTrace& trace = _manager->GetTrace();
        trace.PricingLimit(entryLimit);
        bool watching = trace.IsWatching();

        // Columns inside the margin enter the restricted problem; only those with negative cost join the relaxed solution.
        for ( ; vFirst != vLast; vFirst++) {
            float lagrangianCost = (*vFirst)->getLagrangianCost();
            if (watching && trace.IsWatched((*vFirst)->getName()))
                trace.WatchedVariable((*vFirst)->getName(), lagrangianCost);
            if (lagrangianCost < entryLimit - _config->numerical.epsilon) {
				_manager->MarkVariableForPriceIn(vFirst);
				if (lagrangianCost < -_config->numerical.epsilon)
					relaxed.push_back(*vFirst);
				isAnyVariablePricedIn = true;
            }
		}   
        trace.CommitPriceWatch();
        if (isAnyVariablePricedIn) {
            _manager->CommitPriceIn();
            newLowerBound = _somaMultiplicadores + InitialCost;
            for (Variable* var : relaxed)
                newLowerBound += var->getLagrangianCost();
            return true;
        }
	}
    return false;
}

/************* Teste de parada do Solver lagrangiano ************/
// Matches CheckStopCondition, which runs after UpdateSubgradient has advanced the counter.
bool LagrangianRelaxation::IsLastIteration() const {
    return _iteracoes >= _config->lagrangian.maxIterations;
}

bool LagrangianRelaxation::CheckStopCondition() {

     if ( (_manager->OptimalFound()) || (_iteracoes > _config->lagrangian.maxIterations) ) {
        return true; 
    }

    else if (_config->lagrangian.restart.enabled) {
        if ((_iteracoes % _config->lagrangian.restart.iterations) == 0)
            Restart();
    }

    return false; 
};

void LagrangianRelaxation::Restart() {
    _alfa = (float)_config->lagrangian.initialAlpha;
    _lambda = static_cast<float>(_config->lagrangian.lambda);
    _naoMudouLI = 0;
    _ultimoLI = static_cast<float>(_config->numerical.minusInfinity);
    _ultimoLIHeuristica = _ultimoLI;
    _fracionario = 0;   
    _reStart = true;
    _manager->Restart();
}


Variable* LagrangianRelaxation::ChooseBranchVariableLowLagrangian() {

    VariableIterator vIt, vEnd;
    _manager->GetActiveVariablesRange(vIt, vEnd);
    assert(vIt != vEnd);

    VariableIterator vSelected = std::min_element(vIt, vEnd, CompareLagrangian<Variable*>());
    return CopyBranchVariable(*vSelected);

}

Variable* LagrangianRelaxation::CopyBranchVariable(Variable* var) {
    Variable* copy = var->CopyAndClean(NULL);
    copy->_lagrangianCost = var->getLagrangianCost();
    return copy;
}
Variable* LagrangianRelaxation::ChooseBranchVariableHighIncumbentCost() {

    VariableIterator vIt, vEnd, vSelected;
    VariableIterator vItAll, vEndAll;

    if (_manager->GetIncumbentSolution().size() > 0) {

        std::sort(_manager->GetIncumbentSolution().begin(), _manager->GetIncumbentSolution().end(), GreaterCost <Variable*>());

        VariableIterator vIt, vEnd;
        vIt = _manager->GetIncumbentSolution().begin();
        vEnd = _manager->GetIncumbentSolution().end();

        for (; vIt != vEnd; vIt++) {
            _manager->GetActiveVariablesRange(vItAll, vEndAll);
            for (; vItAll != vEndAll; vItAll++) {
                if ((*vIt)->_name == (*vItAll)->_name)
                    return CopyBranchVariable(*vItAll);
            }
        }

    }

    return ChooseBranchVariableLowLagrangian();
}


 Variable* LagrangianRelaxation::ChooseBranchVariable() {

     if (_config->branchAndBound.variableSelection == VariableSelection::LOW_LAGRANGIAN)
         return ChooseBranchVariableLowLagrangian();

     return ChooseBranchVariableHighIncumbentCost();


 }

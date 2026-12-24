#include "RGPLagrangianRelaxation.h"
#include "RGPManager.h"

#include <stdexcept>
#include <algorithm>

RGPLagrangianRelaxation::RGPLagrangianRelaxation(Configuration *config) :
  LagrangianRelaxation(config) 
{
  _primeira = true;
  _vezes1 = 0;
  _vezes2 = 0;
  _maximofator = 0;
}

RGPLagrangianRelaxation::~RGPLagrangianRelaxation() 
{
}

void RGPLagrangianRelaxation::SetManager(Manager* manager) {
    LagrangianRelaxation::SetManager(manager);
    _rgpManager = dynamic_cast<RGPManager*>(manager);
    if (manager != nullptr && _rgpManager == nullptr)
        throw std::invalid_argument("RGPLagrangianRelaxation requires an RGPManager");
}


// This relaxation considers the cardinality constraint of the RGP problem.
void RGPLagrangianRelaxation::SolveRelaxation(VariableSet& sol, float& valor, float InitialCost) {

	PROFILE("GLOBAL", "SolveRelaxation");
	ComputeLagrangianCosts(valor);
	valor += InitialCost;
	sol.erase(sol.begin(), sol.end());

	//felipe - nunca ordena - Faz apenas a estatística de ordem com 4 * o número de variáveis da solução ótima
	bool naoOrdena = true; 
	
	int Cardinality = _rgpManager->getCardinality();

	if (naoOrdena) {
		_manager->NthElementCustom(4 * Cardinality, CompareLagrangian <Variable*>());
		_ordenou = false;
	}
	else {
		_manager->SortActiveVariables(CompareLagrangian <Variable*>(), SortMode::PARALLEL_MERGE);
		_ordenou = true;
	}

	sol.reserve(Cardinality);

	VariableIterator begin, end;
	_manager->GetActiveVariablesRange(begin, end);

	for (int i = 0; begin != end && i < Cardinality; ++begin, ++i) {
		Variable* var = *begin;
		sol.push_back(var);
		valor += var->_lagrangianCost;
	}

	_manager->GetOutputStream() << std::endl;
}

bool RGPLagrangianRelaxation::ColumnGeneration(VariableSet& relaxed, float& newLowerBound, float InitialCost, bool force) {

	bool isAnyVariablePricedIn = false;
	// Max-heap with the K cheapest variables of the whole problem; becomes the new relaxed solution.
	std::vector<Variable*> cheapest;
	float RelaxedSolutionCost = 0.0;
	float limit = 0.0;
	float bestRC;
	VariableIterator vIt, vLast, bestVar;

	if (force || PricingTrigger() || _manager->OptimalFound()) {
		_lastPricingIteration = _iteracoes;

		for (auto it = relaxed.begin(); it != relaxed.end(); it++) {
			float lagrangianCost = (*it)->getLagrangianCost();
			RelaxedSolutionCost += lagrangianCost;
			if (lagrangianCost > limit) {
				limit = lagrangianCost;
			}
		}
		cheapest.assign(relaxed.begin(), relaxed.end());
		std::make_heap(cheapest.begin(), cheapest.end(), CompareLagrangian<Variable*>());


		_manager->GetPricedOutVariablesRange(vIt, vLast);
		bestRC = limit;
		bestVar = vLast;

		for (; vIt != vLast; ++vIt) {

			Variable* var = *vIt;

			var->initializeLagrangianCost();
			for (int i = 0; i < var->getCoveredConstraints(); i++) {
				var->_lagrangianCost -= var->_constraints[i]->_lagrangian;
			}

			if (var->_lagrangianCost < bestRC) {
				bestRC = var->_lagrangianCost;
				bestVar = vIt;
			}

			if (var->_lagrangianCost < limit - _config->numerical.epsilon) {
				_manager->GetOutputStream() << "x" << var->getName() << " : " << var->getCost() << " -> " << var->_lagrangianCost << std::endl;
				var->logicalPriceIn();
				isAnyVariablePricedIn = true;
			}

			if (var->_lagrangianCost < cheapest.front()->_lagrangianCost) {
				RelaxedSolutionCost += var->_lagrangianCost - cheapest.front()->_lagrangianCost;
				std::pop_heap(cheapest.begin(), cheapest.end(), CompareLagrangian<Variable*>());
				cheapest.back() = var;
				std::push_heap(cheapest.begin(), cheapest.end(), CompareLagrangian<Variable*>());
			}
		}

		if (!isAnyVariablePricedIn && _manager->OptimalFound()) {
			if (bestRC < limit && bestVar != vLast) {
				_manager->MarkVariableForPriceIn(bestVar);
				isAnyVariablePricedIn = true;
				RelaxedSolutionCost += bestRC - cheapest.front()->_lagrangianCost;
			}
		}

		if (isAnyVariablePricedIn) {
			_manager->CommitPriceIn();
			relaxed = cheapest;
			newLowerBound = RelaxedSolutionCost + InitialCost + _somaMultiplicadores;
			return true;
		}
	}
	return false;
}

bool RGPLagrangianRelaxation::FixVariables(VariableSet &solRel, float& valor, float InitialCost) {
   
	float LI = _manager->getLowerBound();
	float LS = _manager->getUpperBound();
	
	_manager->GetOutputStream() << _iteracoes << " : " << LS << " --- " << LI 
		<< " --- " << _somaMultiplicadores + InitialCost << " --- " << valor 
		<< " ---> " << _alfa << std::endl;
	_manager->GetOutputStream() << "Variables : " << _manager->_countFixed << " " 
<< _manager->getActiveVariablesCount() << " " << _manager->_variables.size() << std::endl;


	if ( valor < LI ) 
			return false;
	_vezes1++;
	if ( (LI/LS)  < _config->fixing.activationGapRatio) 
			return false;
	_vezes2++;
	if ( ( LS - valor)  < static_cast<float>(_config->lagrangian.stopGap) ) 
			return false;

	PROFILE("GLOBAL", "FixVariables");
	_manager->GetOutputStream() << "** Fixa Variaveis **" << std::endl;

	// The bound below needs the whole problem, not only the active variables. When pricing already
	// ran in this iteration the value holds for it, and a second pass with the same multipliers finds nothing.
	float wholeProblemValue;
	bool columnsAdded = false;
	if (!PricedInCurrentIteration())
		columnsAdded = ColumnGeneration(solRel, wholeProblemValue, InitialCost, true);
	if (columnsAdded) {
		valor = wholeProblemValue;
		if (valor < LI) return true;
		if ((LS - valor) < static_cast<float>(_config->lagrangian.stopGap)) return true;
	}

	_manager->SortActiveVariables(CompareLagrangian <Variable*>(), SortMode::PARALLEL_MERGE);
	_manager->SortPricedOutVariables(CompareLagrangian <Variable*>(), SortMode::PARALLEL_MERGE);
	_ordenou = true;

	// disabled
	//at first run a lowcost fixation algorithm
	//float V2 = LS - (valor - _manager->GetMaxLagrangian(solRel)) - _config->lagrangian.stopGap;

	float fixingThreshold = LS - static_cast<float>(_config->lagrangian.stopGap);
	int cardinality = _rgpManager->getCardinality();
	int fixedCount = 0;
	RectangleExtendedSegments candidateSegments;

	VariableIterator activeBegin, activeEnd;
	_manager->GetActiveVariablesRange(activeBegin, activeEnd);
	size_t initialActiveCount = std::distance(activeBegin, activeEnd);

	VariableIterator chunkBegin, chunkEnd;
	VariableIterator previousChunkBegin = activeEnd;
	float chunkRatio = static_cast<float>(_config->fixing.fixingStep);
	float testedRatio = chunkRatio;
	bool fixedInChunk = true;

	// Candidates are only marked during the scan: moving them now would break the order the bound relies on.
	while (fixedInChunk && (testedRatio <= _config->fixing.maxFixingRatio)) {
		fixedInChunk = false;
		chunkBegin = activeBegin + static_cast<size_t>(initialActiveCount * (1 - testedRatio));
		chunkEnd = previousChunkBegin;
		previousChunkBegin = chunkBegin;
		testedRatio += chunkRatio;

		for (VariableIterator candidateIt = chunkBegin; candidateIt != chunkEnd; candidateIt++) {
			RGPVariable* candidate = (RGPVariable*)*candidateIt;

			// Bound with the candidate set to 1: adds the K-1 cheapest variables compatible with it,
			// merging the sorted active and priced-out ranges.
			float boundWithCandidate = _somaMultiplicadores + InitialCost + candidate->_lagrangianCost;
			int selectedCount = 1;
			candidate->getExtendedSegments(candidateSegments);

			VariableIterator activeIt, activeLast, pricedOutIt, pricedOutLast;
			_manager->GetActiveVariablesRange(activeIt, activeLast);
			_manager->GetPricedOutVariablesRange(pricedOutIt, pricedOutLast);

			while (selectedCount < cardinality && boundWithCandidate <= fixingThreshold
				&& (activeIt != activeLast || pricedOutIt != pricedOutLast)) {
				RGPVariable* cheapest;
				if (pricedOutIt == pricedOutLast
					|| (activeIt != activeLast && (*activeIt)->_lagrangianCost <= (*pricedOutIt)->_lagrangianCost))
					cheapest = (RGPVariable*)*activeIt++;
				else
					cheapest = (RGPVariable*)*pricedOutIt++;

				if (cheapest == candidate || cheapest->IsFixed() || cheapest->Intersect(candidateSegments))
					continue;
				boundWithCandidate += cheapest->_lagrangianCost;
				selectedCount++;
			}

			if (boundWithCandidate > fixingThreshold) {
				_manager->MarkVariableForFixing(candidateIt);
				fixedCount++;
				fixedInChunk = true;
			}
			else if (selectedCount != cardinality) {
				_manager->GetOutputStream() << "Dif2: ";
				_manager->GetOutputStream() << "x" << candidate->_name << " ++ " << boundWithCandidate << " ++ " << selectedCount << " ++ " << valor << std::endl;
			}
		}
	}
	_manager->CommitFixing();

   if ( fixedCount > 0 ) {
		_manager->GetOutputStream() << "Fixadas: " << fixedCount << std::endl;
		float porc = (float)((float)fixedCount/(float)initialActiveCount); 
		if ( porc > _maximofator ) { 
			_maximofator = porc;
			_manager->GetOutputStream() << "Maior porcentual " << porc << std::endl;
		}
		else _manager->GetOutputStream() << "Porcentual " << porc << std::endl;
		if ( _primeira ) { 
			_manager->GetOutputStream() << "Primeira Fixacao - Fator =  " << LI/LS << std::endl; 
			_primeira = false;
		 }
   }
   _manager->GetOutputStream() << "Total: " << initialActiveCount << std::endl;
   return columnsAdded;
}

/******** SolveRelaxation com restricao de area em baixo **********/
// este codigo e inativo e devera ser checado

void RGPLagrangianRelaxation::Relaxacao2(VariableSet& sol, float& valor, float InitialCost) {

	int i = 0;
	int area = _rgpManager->Area();
	float areaVar;
	float somaArea = 0;
	ComputeLagrangianCosts(valor);
	sol.erase(sol.begin(), sol.end());
	_manager->SortActiveVariables(ComparaArea <Variable*>(),SortMode::PARALLEL_MERGE);

	while (somaArea < area) {
		areaVar = (float)((RGPVariable*)_manager->_variables[i])->Area();
		somaArea += areaVar;
		// _manager->GetOutputStream() << (_manager->_variables[i]->getLagrangianCost() / areaVar) << " ";
		if (somaArea < area) {
			sol.push_back(_manager->_variables[i]);
			valor += _manager->_variables[i]->_lagrangianCost;
			i++;
		}
		else {
			_fracionario = _manager->_variables[i];
			_valorFracionario = ((float)area - somaArea + areaVar) / areaVar;
			valor += _valorFracionario * _manager->_variables[i]->_lagrangianCost;
		}
	}
	//_manager->GetOutputStream() << std::endl;
	//_manager->GetOutputStream() << "TAMANHO :" << sol.size() << std::endl;
}


bool RGPLagrangianRelaxation::TemIntercessao(VariableSet& solHeu, Variable* var) {

	RectangleExtendedSegments candidate;
	((RGPVariable*)var)->getExtendedSegments(candidate);

	for (size_t i = 0; i < _heuristicSolutionSegments.size();		i++) {
		if (RGPVariable::Intersect(candidate,_heuristicSolutionSegments[i])) {
			return true;
		}
	}
	return false;
}



//bool RGPLagrangianRelaxation::TemIntercessao(VariableSet& solHeu, Variable* var) {
//
//	RectangleExtendedSegments segments;
//	((RGPVariable*)var)->getExtendedSegments(segments);
//	for (unsigned int i = 0; i < solHeu.size(); i++) {
//		if (((RGPVariable*)(solHeu[i]))->Intersect(segments)) {
//			return true;
//		}
//	}
//	return false;
//}
//
void RGPLagrangianRelaxation::AddToHeuristicSolution(VariableSet& solution, Variable* variable) {

	solution.push_back(variable);
	RectangleExtendedSegments segments;
	((RGPVariable*)variable)->getExtendedSegments(segments);
	_heuristicSolutionSegments.push_back(segments);

}

void RGPLagrangianRelaxation::ClearHeuristicSolution(VariableSet& solution) {
	solution.erase(solution.begin(), solution.end());
	_heuristicSolutionSegments.clear();
}

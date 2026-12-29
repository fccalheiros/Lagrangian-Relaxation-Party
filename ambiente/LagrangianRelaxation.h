#ifndef _LAGRANGIAN_RELAXATION_H
#define _LAGRANGIAN_RELAXATION_H

#include "Solver.h"

class LagrangianManager;

class LagrangianRelaxation : public Solver {

public:

	LagrangianRelaxation(Configuration * config);

	virtual ~LagrangianRelaxation();

	// Also binds the Lagrangian-typed view of the manager; throws on a mismatched pairing.
	void SetManager(Manager* manager) override;
  
	virtual void Inicializacao();
	virtual void SolveRelaxation(VariableSet& sol, float& valor, float InitialCost);
	virtual bool FixVariables(VariableSet& relaxedSolution, float& relaxedValue, float initialCost);
	virtual bool RunPrimalHeuristic(VariableSet &solRel, VariableSet &solHeu, float &valor, float InitialCost);
	virtual void GenerateCuts(VariableSet &solRel);
	virtual bool Price(VariableSet& relaxed);
	virtual bool ColumnGeneration(VariableSet& relaxed, float &newLowerBound, float InitialCost, bool force = false);
	virtual bool PricingTrigger();
	virtual void UpdateSubgradient(VariableSet &sol);
	virtual bool CheckStopCondition();
	bool IsLastIteration() const override;
	bool PricedInCurrentIteration() const override { return _lastPricingIteration == _iteracoes; }
	void InvalidatePricing() override { _lastPricingIteration = -1; }
	virtual Variable* ChooseBranchVariable();
	void Restart();
	// Fixing statistics gathered over the solve.
	int ValueGatePasses() const { return _fixingValueGatePasses; }
	int GapGatePasses() const { return _fixingGapGatePasses; }
	float MaxFixedRatio() const { return _maxFixedRatio; }

	void ResetIterations() { _iteracoes = 0; _lastPricingIteration = -1; }

	virtual Solver* getNew() { return new LagrangianRelaxation(_config); }

protected:

	LagrangianManager* _lagrangianManager = nullptr;

	void InicializacoesHeuristica(VariableSet& solHeu);
	inline virtual bool TemIntercessao(VariableSet &solHeu, Variable *var); 
	void ComputeLagrangianCosts(float & multiplierSum);
	void ComputeReducedCosts(bool onlyActiveVariables);
	// Traces the bounds and the variable counts of the current iteration.
	void TraceIterationStatus(float relaxedValue, float initialCost);
	void RecordFixing(int fixedCount, size_t consideredCount);

	Variable* ChooseBranchVariableLowLagrangian();
	Variable* ChooseBranchVariableHighIncumbentCost();
	// Copy of a node variable chosen for branching; keeps its lagrangian cost, which the child priority uses.
	Variable* CopyBranchVariable(Variable* var);
	
	virtual void AddToHeuristicSolution(VariableSet & solution, Variable *var);
	virtual void ClearHeuristicSolution(VariableSet& solution);

 protected:

	float _ultimoLI;
	float _ultimoLIHeuristica;
	float _alfa;
	float _lambda;
	int _naoMudouLI;

  
	float _somaMultiplicadores;

	bool _reStart;
	int _lastPricingIteration = -1;

	int _fixingValueGatePasses = 0;
	int _fixingGapGatePasses = 0;
	float _maxFixedRatio = 0;
  
 protected:

	Variable *_fracionario;
	float _valorFracionario;

private:
	std::vector<bool> _heuristicConstraintMask;
};




#endif

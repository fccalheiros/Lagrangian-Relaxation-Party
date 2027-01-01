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
	void Solve(float initialCost, float knownBound) override;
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

	// Best relaxed value known to hold for the whole problem, not only for the active variables.
	float _bestValidLowerBound = 0.0f;
	// Some iteration of the current Solve produced a bound that holds only for the active variables.
	bool _hasUnvalidatedIteration = false;

	// Runs column generation and, when columns enter, takes the bound of the enlarged problem.
	bool PriceInColumns(VariableSet& relaxedSolution, float& relaxedValue, float initialCost, bool force);
	// After columns are priced in, the stored LB may no longer hold: replaces it by the bound of the
	// enlarged problem, or restarts the multipliers when that bound dropped too much. A restart solves
	// the relaxation again, so the rest of the iteration works with the zero multipliers.
	void ReviseLowerBoundAfterPricing(VariableSet& relaxedSolution, float& relaxedValue, float initialCost);
	// Keeps the best bound that holds for the whole problem; returns whether this iteration's bound does.
	bool RecordValidatedBound(float relaxedValue);
	// Exhausted iterations always stop; otherwise optimality counts only for a validated bound.
	bool ShouldStop(bool lastIteration, bool validated, bool columnsAdded);

	// The node is still open and its residual problem fits the MILP limits.
	bool CanCallMILP();
	// Solves the residual problem with the MILP solver and updates the bounds and the incumbent.
	void SolveResidualMILP(float initialCost);

	void TraceStats();
};




#endif

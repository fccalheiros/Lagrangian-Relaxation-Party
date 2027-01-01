#ifndef _SOLVER_H
#define _SOLVER_H

#include <vector>

#include "Variable.h"
#include "Time.h"
#include "Configuration.h"

class Manager;
struct ProblemLimits;

class Solver {
  
 protected:
  
  Manager* _manager;
  Configuration * _config;
  Timer _timer;

 public:

  long int _tempoInicio;
  clock_t  _tempoInicioCpu;
  

  long int _tempoFinal;
  clock_t _tempoFinalCpu;

  int _iteracoes;

  Solver(Configuration * config);
  virtual ~Solver();

  virtual void SetManager(Manager* manager);
  // Called once, when the node starts.
  virtual void Start();
  // Runs the node held by the manager from its current state until it ends or its problem fits stopAt.
  // Returns whether it ended; otherwise another call goes on with it.
  virtual bool Solve(float initialCost, const ProblemLimits& stopAt) = 0;
  // Called once, when the node ends.
  virtual void Finish();


  virtual void SolveRelaxation(VariableSet& sol, float& valor, float InitialCost) {};
  virtual bool RunPrimalHeuristic(VariableSet& solRel, VariableSet& solHeu, float& valor, float InitialCost) { return false; };
  virtual void GenerateCuts(VariableSet& solRel) {} ;
  virtual bool Price(VariableSet& relaxed) { return false; }
  virtual bool ColumnGeneration(VariableSet& relaxed, float& newLowerBound, float InitialCost, bool force = false) { return false; }
  virtual bool PricingTrigger() { return false; }
  virtual void UpdateSubgradient(VariableSet& sol) { };
  // Returns true when it priced in columns.
  virtual bool FixVariables(VariableSet& solRel, float& valor, float InitialCost) { return false; }
  virtual bool CheckStopCondition() { return true; }
  // True in the iteration after which the iteration limit stops the solver.
  virtual bool IsLastIteration() const { return false; }
  // True when pricing ran in the current iteration, so the relaxed value holds for the whole problem.
  virtual bool PricedInCurrentIteration() const { return false; }
  // Called when the multipliers change after pricing in the current iteration.
  virtual void InvalidatePricing() {}
  virtual Variable* ChooseBranchVariable() { return NULL;  }

  virtual Solver* getNew() = 0;

  inline double TotalRunTime() const { return _timer.ElapsedSeconds(); }
  inline double TotalCpuTime() const { return _timer.CpuElapsedSeconds(); }

};
#endif

#ifndef _SOLVER_H
#define _SOLVER_H

#include <vector>

#include "Variable.h"
#include "Time.h"
#include "Configuration.h"

typedef std::vector<Variable *> VariableSet;

class Manager;
class LagrangianManager;

class Solver {
  
 protected:
  
  LagrangianManager* _manager;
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

  void SetManager(LagrangianManager * manager);
  virtual void Inicializacao();
  virtual void Finalizacao();


  virtual void SolveRelaxation(VariableSet& sol, float& valor, float InitialCost) {};
  virtual bool RunPrimalHeuristic(VariableSet& solRel, VariableSet& solHeu, float& valor, float InitialCost) { return false; };
  virtual void GenerateCuts(VariableSet& solRel) {} ;
  virtual bool Price(VariableSet& relaxed) { return false; }
  virtual bool ColumnGeneration(VariableSet& relaxed, float& newLowerBound, float InitialCost) { return false; }
  virtual bool PricingTrigger() { return false; }
  virtual void UpdateSubgradient(VariableSet& sol) { };
  virtual void FixVariables(VariableSet& solRel, float valor, float InitialCost) {};
  virtual bool CheckStopCondition() { return true; }
  virtual Variable* ChooseBranchVariable() { return NULL;  }

  virtual Solver* getNew() { return new Solver(_config); }

  inline double TotalRunTime() const { return _timer.ElapsedSeconds(); }

};
#endif

#ifndef _SOLVER_H
#define _SOLVER_H

#include <vector>

#include "Variable.h"
#include "Time.h"
#include "Configuration.h"

typedef std::vector<Variable *> VariableSet;

class LagrangianManager;

class Solver {
  
 protected:
  
  LagrangianManager * _manager;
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

  virtual void setLagrangianManager(LagrangianManager * mes);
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

  virtual Solver* getNew() { return new Solver(_config);  }

  inline double TotalRunTime() const { return _timer.ElapsedSeconds(); }

};

template <class T = Variable*> struct  CompareLagrangian  {
public:

    bool  operator() (Variable* v1, Variable* v2) {

        // Deve verificar se v1 e v2 sao "ativas" 
        float custo1 = v1->_lagrangianCost;
        float custo2 = v2->_lagrangianCost;

        if (custo1 < custo2) return true;

        if (custo1 == custo2)
            if (v1->_name < v2->_name) return true;

        return false;
    }

};

template <class T = Variable*> struct  NotCompareLagrangian {
public:

    bool  operator() (Variable* v1, Variable* v2) {
        // Deve verificar se v1 e v2 sao "ativas" 
        float custo1 = v1->_lagrangianCost;
        float custo2 = v2->_lagrangianCost;

        if (custo1 > custo2) return true;

        if (custo1 == custo2)
            if (v1->_name < v2->_name) return true;

        return false;
    }

};


template <class T = Variable*> struct  LessCost {
public:

    bool  operator() (Variable* v1, Variable* v2) {

        // Deve verificar se v1 e v2 sao "ativas" 
        float custo1 = v1->_cost;
        float custo2 = v2->_cost;

        if (custo1 < custo2) return true;

        if (custo1 == custo2)
            if (v1->_name < v2->_name) return true;

        return false;
    }

};

template <class T = Variable*> struct  GreaterCost  {
public:

    bool  operator() (Variable* v1, Variable* v2) {
        // Deve verificar se v1 e v2 sao "ativas" 
        float custo1 = v1->_cost;
        float custo2 = v2->_cost;

        if (custo1 > custo2) return true;

        if (custo1 == custo2)
            if (v1->_name < v2->_name) return true;

        return false;
    }

};

template <class T> struct  ComparaCobertura  {
public:
    ComparaCobertura() { }

    bool  operator() (Variable* v1, Variable* v2) {
        // Deve verificar se v1 e v2 sao "ativas" 
        float custo1 = v1->_lagrangianCost / v1->getCoveredConstraints();
        float custo2 = v2->_lagrangianCost / v2->getCoveredConstraints();

        if (custo1 < custo2) {
            if (custo2 > 0)
                return true;
        }
        else if (custo2 < custo1) {
            if (custo1 < 0)
                return true;
        }
        else if (v1->_name < v2->_name)
            return true;

        return false;
    }

};

#endif

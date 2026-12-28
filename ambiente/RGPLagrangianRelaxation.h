#ifndef _RGPLagrangianRelaxation_H
#define _RGPLagrangianRelaxation_H

#include "LagrangianRelaxation.h"
#include "Manager.h"
#include "RGPVariable.h"

class RGPManager;


class RGPLagrangianRelaxation : public LagrangianRelaxation {
  
 public:
  
  RGPLagrangianRelaxation(Configuration * config);
  ~RGPLagrangianRelaxation();

  // Also binds the RGP-typed view of the manager; throws on a mismatched pairing.
  void SetManager(Manager* manager) override;

  virtual bool FixVariables(VariableSet &solRel, float& valor, float InitialCost);
  virtual void SolveRelaxation(VariableSet& sol, float& valor, float InitialCost);
  virtual bool ColumnGeneration(VariableSet& relaxed, float& newLowerBound, float InitialCost, bool force = false);

  void Relaxacao2(VariableSet& sol, float& valor, float InitialCost);

  virtual Solver* getNew() { return new RGPLagrangianRelaxation(_config); }
  
protected:

    RGPManager* _rgpManager = nullptr;

    inline virtual bool TemIntercessao(VariableSet& solHeu, Variable* var);
    void AddToHeuristicSolution( VariableSet& solution, Variable* variable) override;
    void ClearHeuristicSolution(VariableSet& solution) override;

private:
    std::vector<RectangleExtendedSegments> _heuristicSolutionSegments;

    int MarkFixableVariables(VariableIterator rangeBegin, VariableIterator rangeEnd,
        float baseBound, float fixingThreshold, float relaxedValue);
};


template <class T> struct ComparaArea  {
public:
    ComparaArea() { }

    bool  operator() (Variable* v1, Variable* v2) {
        // Deve verificar se v1 e v2 sao "ativas" 
        float custo1 = v1->_lagrangianCost / ((float)((RGPVariable*)v1)->Area());
        float custo2 = v2->_lagrangianCost / ((float)((RGPVariable*)v2)->Area());

        if (custo1 < custo2) {
            if (custo2 < 0) return false;
            return true;
        }

        if (custo2 < custo1) {
            if (custo1 < 0) return true;
            return false;
        }

        if (v1->_name < v2->_name)
            return true;

        return false;
    }

};

#endif

#include "Solver.h"
#include "Manager.h"
#include <iomanip>
#include <iostream>



Solver::Solver(Configuration * config) :
	_manager(0),
	_tempoInicio(0),
	_tempoInicioCpu(0),
	_tempoFinal(0),
    _tempoFinalCpu(0),
	_iteracoes(0),
	_config(config)
{}

Solver::~Solver() {}

void Solver::SetManager(Manager *manager){
	_manager = manager;
}

void Solver::Inicializacao() { 
	_timer.Reset();
};

void Solver::Finalizacao() {
}


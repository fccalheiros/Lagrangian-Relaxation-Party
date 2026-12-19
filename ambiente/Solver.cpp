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

void Solver::SetManager(LagrangianManager *manager){
	_manager = manager;
}

void Solver::Inicializacao() { 
	_timer.Reset();
};

void Solver::Finalizacao() {
	((Manager *)_manager)->GetOutputStream() << std::fixed << std::setprecision(2)
		<< "Execution time : " << _timer.ElapsedSeconds() << " s" << std::endl
		<< "CPU time       : " << _timer.CpuElapsedSeconds() << " s" << std::endl
		<< std::defaultfloat
		<< "Iterations     : " << _iteracoes << std::endl;
}


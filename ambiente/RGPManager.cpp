#include "RGPManager.h"
#include "Time.h"

#include <stdio.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <tuple>



RGPManager::RGPManager(Configuration* config, std::shared_ptr<ParallelSorter> sorter, ObjectiveSense direction)
    : RGPManager(config, nullptr, sorter, direction)
{
}

RGPManager::RGPManager(Configuration* config,  Solver* solver, std::shared_ptr<ParallelSorter> sorter, ObjectiveSense  direction) :
  LagrangianManager(config, solver, sorter, direction, 4, 0),
    _colunas(0),
    _colunas2(0),
    _colunas3(0),
    _colunas4(0),
    _JaImprimiu(true),
    _numPoints(0),
    _gridSize(0)
{
    _cutoffForPricing = static_cast<float>(config->columnGeneration.priceOutCutoff);
    if (_cutoffForPricing == 0) _cutoffForPricing = static_cast<float>(config->numerical.plusInfinity);
}

RGPManager::RGPManager(RGPManager* m) :
    LagrangianManager( (LagrangianManager *) m),
    _colunas(m->_colunas),
    _colunas2(m->_colunas2),
    _colunas3(m->_colunas3),
    _colunas4(m->_colunas4),
    _JaImprimiu(m->_JaImprimiu),
    _numPoints(m->_numPoints),
    _gridSize(m->_gridSize)
{

}

LagrangianManager* RGPManager::CopyAndClean(Manager* manager, bool dropFixed, bool keepPricedOut) {
    LagrangianManager* m = static_cast<LagrangianManager*>(manager);

    RGPManager* m1;
    if (m == NULL) {
        m = new RGPManager(this);
        m1 = (RGPManager*)m;
    }
    else {
         m1 = (RGPManager*)m;
         m1->_colunas      = _colunas;
         m1->_colunas2     = _colunas2;
         m1->_colunas3     = _colunas3;
         m1->_colunas4     = _colunas4;
         m1->_JaImprimiu   = _JaImprimiu;
         m1->_nonZeroCount          = _nonZeroCount;
         m1->_numPoints = _numPoints;
         m1->_gridSize        = _gridSize;
    }

    m1->_instancePoints = _instancePoints;

    return LagrangianManager::CopyAndClean(m, dropFixed, keepPricedOut);
}

void RGPManager::SetVariableForBranch(Variable* v, short int value) {
    LagrangianManager::SetVariableForBranch(v, value);
    if (value == 1)
        _numPoints--;
}

RGPManager::~RGPManager() { }

void RGPManager::ReadProblem(char *arq) {
    int pt;
    int x,y;

    FILE *fp = fopen(arq,"r");
    if ( fp == 0 ) {
        std::cerr << "File not found: " << arq << std::endl;
        exit(1);
    }
  
    std::ignore = fscanf(fp,"%d\n",&_numPoints);
    std::ignore = fscanf(fp,"%d\n",&_gridSize);

    for (pt=0; pt < _numPoints; pt++) {
        std::ignore = fscanf(fp,"%d %d\n",&x,&y);
        _instancePoints.Insere(x,y);
    }
    fclose(fp);

    _instancePoints.FinalizaGrid(0,_gridSize,0,_gridSize);

    TraceInstancePoints();

	ExtractInstanceNumber(arq);
    
}

void RGPManager::CreateProblem() {
    int i;
    size_t numConstraints = static_cast<size_t>((_numPoints+1)*(_numPoints+1));
	size_t estimatedVariableCount = static_cast<size_t>(3 * numConstraints * _numPoints);
    GridIterator x1,y1,x2,y2, fimx, fimy;

    _constraints.reserve(numConstraints + 1);
	_variables.reserve(estimatedVariableCount);
    for (i=0; i < numConstraints; i++) 
        InsertConstraint( new Constraint(1, ConstraintSign::Equal, 0, 0) );        

    InsertConstraintND(new Constraint(static_cast<float>(getCardinality()), ConstraintSign::Equal, 0,
        static_cast<int>(estimatedVariableCount)));

    _instancePoints.LimiteGridX(x1,fimx);

    for (; x1 != ( fimx-1 ) ; x1++) {
        for (x2=x1+1; x2 != fimx; x2++) {
            _instancePoints.LimiteGridY(y1,fimy);
            for (; y1 != ( fimy-1 ); y1++) {
                for (y2=y1+1; y2 != fimy; y2++) {
	                if ( !VerificaTerminalDentro(x1,y1,x2,y2) ) {
	                    if ( !VerificaTerminalNoCorner(x1,y1,x2,y2) ) 
	                        if ( !VerificaSteiners(x1,y1,x2,y2) ) {
		                        CreateVariable(x1,y1,x2,y2);
	                        }
	                }
	                else break;
                }
            }
        }
    }

    PostGenerationConstraintsReduction();

    // The grid is square, but the record allows rectangular ones.
    _trace.ProblemStats(_gridSize, _gridSize, _numPoints, _colunas, _colunas2, _colunas3, _colunas4,
        _constraints.size(), _nonZeroCount);

    _variableCount = _colunas4;
}

void RGPManager::PostProblemCreationPriceOut() {
    VariableIterator it, last;
    bool perConstraint = (_config->columnGeneration.priceOutStrategy == PriceOutStrategy::COST_PER_CONSTRAINT);

     for (GetActiveVariablesRange(it, last); it != last; it++) {
         float measure = (*it)->getCost();
         if (perConstraint && (*it)->getCoveredConstraints() > 0)
             measure /= (*it)->getCoveredConstraints();
         if (measure > _cutoffForPricing) {
             MarkVariableForPriceOut(it);
             _colunas4--;
		 }
	 }
	 _variableCount = _colunas4;
}

bool RGPManager::VerificaTerminalDentro(GridIterator x1, GridIterator y1, GridIterator x2, GridIterator y2) {
    x1++;
    int y;
    for(; x1 != x2; x1 ++) {
        y = _instancePoints.retornaY(*x1);
        if ( ( y > *y1) && (y < *y2) )
            return true;  /* Achou terminal dentro do retangulo */
    }
    _colunas++;
    return false;
}

bool RGPManager::VerificaTerminalNoCorner(GridIterator x1, GridIterator y1, GridIterator x2, GridIterator y2) {
    int y = _instancePoints.retornaY(*x1);
    if ( ( y == *y1) || (y == *y2) ) 
        return true;
  
    y = _instancePoints.retornaY(*x2);
    if ( (y == *y1) || (y == *y2) ) 
        return true;

    _colunas2++;
    return false;
}

bool RGPManager::VerificaSteiners(GridIterator x1, GridIterator y1, GridIterator x2, GridIterator y2) {
    int cpy1 = _instancePoints.retornaY(*x1);
    int cpy2 = _instancePoints.retornaY(*x2);
    int cpx1 = _instancePoints.retornaX(*y1);
    int cpx2 = _instancePoints.retornaX(*y2);
  
    if ( cpy1 > 0 ) {
        if ( (cpy1 < *y1) && (cpx1 < *x1) && (cpx1 > 0) ) return true;
        if ( (cpy1 > *y2) && (cpx2 < *x1) && (cpx2 > 0) ) return true;
    }
  
    if ( cpy2 > 0 ) {
        if ( (cpy2 < *y1) && (cpx1 > *x2) && (cpx1 > 0) ) return true;
        if ( (cpy2 > *y2) && (cpx2 > *x2) && (cpx2 > 0) ) return true; 
    }

    _colunas3++;
    return false;
}


/*************************************************************************/
/* Insercao da variavel nas listas internas do gerente e nas restricoes. */
/* Gera a informacao sobre as propriedades geometricas das variaveis     */
/*************************************************************************/

void RGPManager::CalculaSegmentos(RGPVariable *var, int px1, int py1, int px2, int py2) {
    int vy1, vy2, hx1, hx2;

    vy1 = _instancePoints.retornaY(px1);
    if ( (vy1 == -1) || (vy1 == _gridSize) ) var->setLeftVerticalAlignment(py1);
    else if ( vy1 < py1 ) var->setLeftVerticalAlignment( _instancePoints.retornaYDelta(vy1,-1) );
    else if ( vy1 > py2 ) var->setLeftVerticalAlignment( _instancePoints.retornaYDelta(vy1,1) );  
    else var->setLeftVerticalAlignment( vy1 );
  
    vy2 = _instancePoints.retornaY(px2);
    if ( (vy2 == -1) || (vy2 == _gridSize) ) var->setRightVerticalAlignment(py1);
    else if ( vy2 < py1 ) var->setRightVerticalAlignment( _instancePoints.retornaYDelta(vy2,-1) );
    else if ( vy2 > py2 ) var->setRightVerticalAlignment( _instancePoints.retornaYDelta(vy2,1) );
    else var->setRightVerticalAlignment( vy2 );
  
    hx1 = _instancePoints.retornaX(py1);
    if ( (hx1 == -1) || (hx1 == _gridSize) ) var->setTopHorizontalAlignment(px1);
    else if ( hx1 < px1 ) var->setTopHorizontalAlignment( _instancePoints.retornaXDelta(hx1,-1) );
    else if ( hx1 > px2 ) var->setTopHorizontalAlignment( _instancePoints.retornaXDelta(hx1,1) );
    else var->setTopHorizontalAlignment( hx1 );

    hx2 = _instancePoints.retornaX(py2);
    if ( (hx2 == -1) || (hx2 == _gridSize) ) var->setBottomHorizontalAlignment(px1);
    else if ( hx2 < px1 ) var->setBottomHorizontalAlignment( _instancePoints.retornaXDelta(hx2,-1) );
    else if ( hx2 > px2 ) var->setBottomHorizontalAlignment( _instancePoints.retornaXDelta(hx2,1) );
    else var->setBottomHorizontalAlignment( hx2 );
  
}


void RGPManager::CreateVariable(GridIterator x1, GridIterator y1, GridIterator x2, GridIterator y2) {
    int custo = 0;
    int segHorizontal, segVertical;
  
    RGPVariable *var;
    int nome = _colunas3-1;

    segHorizontal = *x2 - *x1;
    if ( *y1 == 0 ) custo += 2 * segHorizontal;
    else custo += segHorizontal;
    if ( *y2 == _gridSize ) custo += 2 * segHorizontal;
    else custo += segHorizontal;
  
    segVertical = *y2 - *y1;
    if ( *x1 == 0 ) custo += 2 * segVertical;
    else custo += segVertical;
    if ( *x2 == _gridSize ) custo += 2 * segVertical;
    else custo += segVertical;
 
    //float fator = (x2-x1) / (y2-y1);
    //if ( (fator < 0.333 ) || ( fator > 3 ) ) return; 
    //if (  ( (segVertical/segHorizontal) < 2/3 ) || ( (segVertical/segHorizontal) > 3/2) )
    //   return;
    

    var = new RGPVariable((float) custo,nome,*x1,*y1,*x2,*y2);
    CalculaSegmentos(var,*x1,*y1,*x2,*y2);

    _colunas4++;
    InsertVariable(var);
    InsertVariableIntoConstraint(var);
    getConstraintND(0)->InsertVariable(var, 1);

}

void RGPManager::InsertVariableIntoConstraint(Variable *var1) {

    int Ix1,Ix2,Iy1,Iy2;
    int Ix,Iy;
    int x1,x2,y1,y2;
    int line;

    RGPVariable *var = (RGPVariable *) var1;

    var->getRectangle(x1,y1,x2,y2);

    Ix1 = _instancePoints.retornaIndiceX(x1);
    Ix2 = _instancePoints.retornaIndiceX(x2);
    Iy1 = _instancePoints.retornaIndiceY(y1);
    Iy2 = _instancePoints.retornaIndiceY(y2);

    line = ( _numPoints + 1 ) * Iy1;
    var->reserveConstraints((Iy2 - Iy1) * (Ix2 - Ix1));
    for ( Iy=Iy1; Iy < Iy2; Iy++ ) {
        for ( Ix=Ix1; Ix < Ix2; Ix++) {
            var->addConstraint( _constraints[static_cast<size_t>(line + Ix)] );
            _nonZeroCount++;
        }
        line += (_numPoints+1);
    }

}

void RGPManager::TraceInstancePoints() {
    std::ostringstream points, gridX, gridY;
    PointsIterator it, last;
    _instancePoints.LimitePontosX(it, last);
    for (bool first = true; it != last; it++, first = false)
        points << (first ? "[" : ",") << "[" << (*it).first << "," << (*it).second << "]";
    GridIterator g, gEnd;
    _instancePoints.LimiteGridX(g, gEnd);
    for (bool first = true; g != gEnd; g++, first = false)
        gridX << (first ? "[" : ",") << *g;
    _instancePoints.LimiteGridY(g, gEnd);
    for (bool first = true; g != gEnd; g++, first = false)
        gridY << (first ? "[" : ",") << *g;
    _trace.InstancePoints(points.str() + "]", gridX.str() + "]", gridY.str() + "]");
}

void RGPManager::PostGenerationConstraintsReduction() {

    GridIterator x, fimx;
    int y,Iy,Ix, index;

    std::ostringstream eliminated;
    eliminated << "[";
    _instancePoints.LimiteGridX(x,fimx);

    for (x ++; x != ( fimx-1 ) ; x++) {
        y =  _instancePoints.retornaY(*x);
        Ix = _instancePoints.retornaIndiceX(*x);
        Iy = _instancePoints.retornaIndiceY(y);

        index = (_numPoints + 1)*Iy + Ix;
		// delegate memory managemenet to the base class, just mark the constraint for deletion
        _constraints[index]->LogicalDelete();
        eliminated << (eliminated.tellp() > 1 ? "," : "") << "[" << index << "," << *x << "," << y << "]";
    }
    eliminated << "]";
    _trace.EliminatedConstraints(eliminated.str());
} 


void RGPManager::Solve(float InitialCost, float KnownBound) {

    if ( _colunas3 < 50000 ) _JaImprimiu = true;
    LagrangianManager::Solve(InitialCost,KnownBound);

}


void RGPManager::CustomProcessing() {
    if ( (!_JaImprimiu) && (  _colunas3 - _countFixed < 50000 ) )  {

        std::string file = DefaultFilePrefix() + ".lp";
        FILE *saida = fopen(file.c_str(),"w");
        ImprimeLP(saida);
        fclose(saida);

        _JaImprimiu = true;

        _trace.ReducedLP(file);

    }
}


int RGPManager::Guilhotina() {
    GridIterator x1,x2,y1,y2;
    _instancePoints.LimiteGridX(x1,x2);
    _instancePoints.LimiteGridY(y1,y2);
    return ( GuilhotinaRecursivo(*x1,*y1,*(--x2),*(--y2)) );
}

int RGPManager::GuilhotinaRecursivo(int x1, int y1, int x2, int y2) {
    int numeroPontos = 0;
    int valorCorte   = 10000;
    int cv,ch;
    int px,py;

    for ( int i = 1; i <= _numPoints ; i ++ ) {
        _instancePoints.retornaPontoX(px,py,i);
        if ( (px > x1) && ( px < x2 )  && ( py > y1) && (py < y2) ) {
            numeroPontos++;
            cv =  GuilhotinaRecursivo(x1,y1,px,y2);
            cv += GuilhotinaRecursivo(px,y1,x2,y2);
            cv += (y2-y1);
            ch =  GuilhotinaRecursivo(x1,y1,x2,py);
            ch += GuilhotinaRecursivo(x1,py,x2,y2);
            ch += (x2-x1);
            if ( cv < valorCorte ) valorCorte = cv;
            if ( ch < valorCorte ) valorCorte = ch;
        }
    }
    if ( numeroPontos == 0 ) return 0;
    return valorCorte;
}

// The best solution as JSON. Multiline is the solution file layout: one point list line and one line per variable.
std::string RGPManager::SolutionJson(float bestValue, bool optimal, bool multiline) {

    const char* newLine = multiline ? "\n" : "";
    const char* indent = multiline ? "  " : "";
    const char* variableIndent = multiline ? "    " : "";

    std::ostringstream out;
    out << "{" << newLine;
    out << indent << "\"instance\": \"" << DefaultFilePrefix() << "\"," << newLine;
    // The grid is square, but the format allows rectangular ones.
    out << indent << "\"grid\": { \"width\": " << _gridSize << ", \"height\": " << _gridSize << " }," << newLine;
    out << indent << "\"bestValue\": " << bestValue << "," << newLine;
    out << indent << "\"optimal\": " << (optimal ? "true" : "false") << "," << newLine;

    out << indent << "\"points\": [";
    PointsIterator it,last;
    _instancePoints.LimitePontosX(it,last);
    for (bool first = true; it != last; it++, first = false) {
        out << (first ? "" : ", ") << "[" << (*it).first << ", " << (*it).second << "]";
    }
    out << "]," << newLine;

    out << indent << "\"variables\": [" << newLine;
    int x1, y1, x2, y2;
    for (size_t i = 0; i < _incumbentSolution.size(); i++) {
        Variable* var = _incumbentSolution[i];
        static_cast<RGPVariable*>(var)->getRectangle(x1, y1, x2, y2);
        out << variableIndent << "{ \"id\": " << var->getName() << ", \"rectangle\": ["
            << x1 << ", " << y1 << ", " << x2 << ", " << y2 << "] }"
            << (i + 1 < _incumbentSolution.size() ? "," : "") << newLine;
    }
    out << indent << "]" << newLine;
    out << "}";
    return out.str();
}

void RGPManager::PrintSolution(std::string filename, float bestValue, bool optimal) {
    std::ofstream file(filename);
    file << SolutionJson(bestValue, optimal, true) << std::endl;
}

void RGPManager::AppendRectangles(std::ostream& out, const std::vector<Variable*>& variables, bool& first) {
    int x1, y1, x2, y2;
    for (Variable* var : variables) {
        static_cast<RGPVariable*>(var)->getRectangle(x1, y1, x2, y2);
        out << (first ? "" : ",") << "[" << var->getName() << "," << x1 << "," << y1 << "," << x2 << "," << y2 << "]";
        first = false;
    }
}

void RGPManager::OnIncumbentImproved(float value) {
    std::ostringstream variables;
    bool first = true;
    variables << "[";
    // The node incumbent lacks the variables fixed to one on the path from the root.
    AppendRectangles(variables, _incumbentSolution, first);
    AppendRectangles(variables, GetBranchFixedToOne(), first);
    variables << "]";
    _trace.Incumbent(value, variables.str());
}

void RGPManager::FinalStats() {
    LagrangianManager::FinalStats();
    RefreshIncumbentLagrangianCosts();
    _trace.Variables("is", _incumbentSolution);
}

std::string RGPManager::DefaultFilePrefix() {
    std::stringstream fileName;
    fileName << "w" << _gridSize << "h" << _gridSize << "n" << _numPoints << "i" << _instanceNumber;
    return fileName.str();
}

void RGPManager::ExtractInstanceNumber(const char* filename)  {
    if (!filename) return;

    // Only the file name: folders in the path may contain an 'i'.
    const char* p = filename;
    for (const char* c = filename; *c; ++c) {
        if (*c == '/' || *c == '\\') p = c + 1;
    }

    while (*p && *p != 'i') ++p;
    if (*p != 'i') return;

    ++p; // skip 'i'

    int value = 0;
    bool found = false;

    while (*p && isdigit(static_cast<unsigned char>(*p))) {
        found = true;
        value = value * 10 + (*p - '0');
        ++p;
    }

    _instanceNumber = found ? value : 0;
}



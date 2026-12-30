#include "Constraint.h"


Constraint::Constraint()
    : Constraint(1.0f, ConstraintSign::Equal, 0.0f, 50) {
}

Constraint::Constraint(float rhs, ConstraintSign sign = ConstraintSign::Equal, float ml = 0, int varCount = 50):
    _rhs(rhs),
    _sense(sign),
    _lagrangian(ml),
    _index(0),
    _deleted(false),
    _covered(false),
    _key(0)
{
    _variables.reserve(varCount);
}

Constraint::Constraint(Constraint* r)
    : Constraint(r->_rhs, r->_sense, 0.0f, static_cast<int>(r->_variables.size()))
{
    _index = r->_index;
    _deleted = r->_deleted;
    _covered = r->_covered;
}


Constraint* Constraint::CopyAndClean(Constraint* r) 
{
    if (r == NULL) {
        r = new Constraint(this);
    }
    else {
        r->_rhs = _rhs;
        r->_sense = _sense;
        r->_lagrangian = 0;
        r->_index = _index;
        r->_covered = _covered;
    }
    return r;
}


Constraint::~Constraint() 
{
    _variables.erase(_variables.begin(), _variables.end());
}


int Constraint::Degree() {
    VariableIterator it, itFim;
    ConstraintIterators(it, itFim);
    return static_cast<int>(std::distance(it,itFim));
}


bool Constraint::setDirection(ConstraintSign dir) {
    _sense = dir;
    return true;
}

void Constraint::setLagrangian(float ml) {
    _lagrangian = ml;
    if ( _sense  == ConstraintSign::LowerEqual ) {
        if ( _lagrangian > 0 )
            _lagrangian = 0;
    }

}


void Constraint::ConstraintIterators(VariableIterator& begin, VariableIterator& end) {
    begin = _variables.begin();
    end   = _variables.end();
}

void Constraint::SortVariablesByName()
{ 
    VariableIterator it;
    VariableIterator itFim;
    ConstraintIterators(it, itFim);
    std::sort(it, itFim, CompareNames <Variable*>());
}

void Constraint::CleanUpConstraint() {
    _variables.erase(_variables.begin(), _variables.end());
}



void Constraint::InsertVariable(Variable* var, float coef) {
    size_t i = _variables.size();
    size_t j = _variables.capacity();
    if (i == j) {
        i = static_cast<size_t>(2*i);
        _variables.reserve(i);
    }
    _variables.push_back(var);
}

void Constraint::RemoveVariable(VariableIterator & it) {
    _variables.erase(it);
}

void Constraint::ComputeKey() {
    _key = 0;
    for (Variable* var : _variables)
        _key += static_cast<unsigned int>(var->_name);
}

bool Constraint::Compare(Constraint* other) {

    if (_key != other->getKey())
        return false;

    if (_variables.size() != other->_variables.size())
        return false;

    VariableIterator comeco, fim;
    other->ConstraintIterators(comeco, fim);
    for (; comeco != fim; comeco++) {
        if (getCoefficient((*comeco)) == 0)
            return false;
    }

    if (_rhs > other->getRHS())
        _rhs = other->getRHS();

    return true;

}

float Constraint::getIntercession(std::vector <Variable*>& sol)
{
    float count = 0;
    size_t solSize = sol.size();
    size_t i;
    VariableIterator begin, end;

    for (ConstraintIterators(begin, end), i = 0; i < solSize; i++) {
        begin = std::lower_bound(begin, end, sol[i], CompareNames <Variable*>());
        if (begin == end) return count;
        if ((*begin)->_name == sol[i]->_name)
            count++;
    }

    return count;
}


float Constraint::getCoefficient(Variable* var)
{
    VariableIterator it, itFim;

    ConstraintIterators(it, itFim);
    if (binary_search(it, itFim, var, CompareNames <Variable*>()))
        return 1;
    return 0;
}



void Constraint::Print(FILE* fp) {
    int i = 1;
    VariableIterator it, itFim;

    ConstraintIterators(it, itFim);

    if (it == itFim) return;

    fprintf(fp, "x%d", (*it)->getName());

    for (it++; it != itFim; it++) {
        if ((i % 12) == 0) fprintf(fp, "\n");
        fprintf(fp, " + x%d", (*it)->getName());
        i++;
    }
    if (_sense == ConstraintSign::LowerEqual)
        fprintf(fp, "<");

    fprintf(fp, "= %f\n", _rhs);
    fflush(fp);
}


void Constraint::PrintBeasley() {
    int i = 0;
    VariableIterator it, itFim;
    
    ConstraintIterators(it, itFim);
    std::cout << std::distance(it,itFim);

    for (; it != itFim; it++) {
        if ((i % 12) == 0) std::cout << "\n";
        std::cout << (((*it)->_name) + 1) << " ";
        i++;
    }
}

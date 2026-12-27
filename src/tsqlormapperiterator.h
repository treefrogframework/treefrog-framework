#pragma once
#include <TSqlORMapper>


template <class T>
class TSqlORMapperIterator {
public:
    TSqlORMapperIterator(const TSqlORMapper<T> &mapper) :
        _m(&mapper), _i(0), _n(_m->rowCount()) { }

    bool hasNext() const { return _i >= 0 && _i < _m->rowCount(); }
    bool hasPrevious() const { return _i > 0 && _i <= _m->rowCount(); }
    T next()
    {
        _n = _i++;
        return _m->value(_n);
    }
    T previous()
    {
        _n = --_i;
        return _m->value(_n);
    }
    void toBack() { _i = _n = _m->rowCount(); }
    void toFront()
    {
        _i = 0;
        _n = _m->rowCount();
    }
    T value() const { return _m->value(_n); }

private:
    TSqlORMapperIterator(const TSqlORMapperIterator<T> &);
    TSqlORMapperIterator<T> &operator=(const TSqlORMapperIterator<T> &);

    const TSqlORMapper<T> *_m;
    int _i, _n;
};


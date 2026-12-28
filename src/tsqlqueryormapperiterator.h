#pragma once
#include <TSqlQueryORMapper>


template <class T>
class TSqlQueryORMapperIterator {
public:
    TSqlQueryORMapperIterator(TSqlQueryORMapper<T> &mapper) :
        _m(&mapper), _it(0) { }

    bool hasNext() const { return (_it >= 0 && _it < _m->size()); }
    bool hasPrevious() const { return (_it > 0 && _it <= _m->size()); }
    T next();
    T previous();
    void toBack()
    {
        _m->last();
        _it = _m->size();
    }
    void toFront()
    {
        _m->first();
        _it = 0;
    }
    T value() const { return _m->value(); }

private:
    TSqlQueryORMapperIterator(const TSqlQueryORMapperIterator<T> &);
    TSqlQueryORMapperIterator<T> &operator=(const TSqlQueryORMapperIterator<T> &);

    TSqlQueryORMapper<T> *_m;
    int _it;
};


/*!
  Returns the next object and advances the iterator by one position.
*/
template <class T>
inline T TSqlQueryORMapperIterator<T>::next()
{
    if (_it++ != _m->at()) {
        _m->next();
    }
    return _m->value();
}

/*!
  Returns the previous object and moves the iterator back by one
  position.
*/
template <class T>
inline T TSqlQueryORMapperIterator<T>::previous()
{
    if (--_it != _m->at()) {
        _m->previous();
    }
    return _m->value();
}


/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <QSqlDatabase>
#include <QSqlField>
#include <TCriteria>
#include <TCriteriaConverter>

/*!
  \class TCriteria
  \brief The TCriteria class represents the conditions to retrieve objects from a
  database, i.e. a WHERE clause.

  The properties are specified by the enum of the object class, such as
  BlogObject::Title. The conditions are combined by add(), addOr() and the
  operators &&, || and !.

  \code
  // title LIKE 'Qt%'
  TCriteria cri(BlogObject::Title, TSql::Like, "Qt%");

  // (title LIKE 'Qt%') AND (id BETWEEN 10 AND 20)
  cri.add(BlogObject::Id, TSql::Between, 10, 20);

  // id IN (1, 2, 3)
  TCriteria in(BlogObject::Id, TSql::In, QVariantList {1, 2, 3});

  // (body IS NULL OR body = '') AND NOT (id = 5)
  TCriteria cri2 = TCriteria(BlogObject::Body, TSql::IsEmpty) && !TCriteria(BlogObject::Id, 5);

  TSqlORMapper<BlogObject> mapper;
  mapper.find(cri2);
  \endcode

  add() and addOr() combine the whole of the current conditions with the new one,
  in the order of the calls; e.g. a.add(b).addOr(c) means "(a AND b) OR c".
  The values are escaped, therefore values given by users can be used. But the
  wildcards of LIKE, '%' and '_', in the values are effective.

  An empty criteria means no condition, i.e. all objects.

  A condition that isn't valid outputs a warning and matches no object, even if it's
  negated by the operator !. For example, TSql::Between with NULL, the string "abc"
  for a numeric property of a SQL database, and an operator that MongoDB doesn't
  support, such as TSql::Like.
  \sa TSqlORMapper, TMongoODMapper, TSql::ComparisonOperator, TMongo::ComparisonOperator
*/

/*!
  Constructs an empty criteria.
*/
TCriteria::TCriteria() :
    _logiOp(None)
{
}

/*!
  Copy constructor.
*/
TCriteria::TCriteria(const TCriteria &other) :
    _cri1(other._cri1),
    _cri2(other._cri2),
    _logiOp(other._logiOp)
{
}

/*!
  Constructs a criteria that the \a property meets the operator \a op without a
  value. The \a op must be TSql::IsNull, TSql::IsNotNull, TSql::IsEmpty or
  TSql::IsNotEmpty.
*/
TCriteria::TCriteria(int property, TSql::ComparisonOperator op) :
    _logiOp(None)
{
    _cri1 = QVariant::fromValue(TCriteriaData(property, op));
}

/*!
  Constructs a criteria that the \a property is equal to the value \a val. To
  compare with NULL, use TSql::IsNull.
*/
TCriteria::TCriteria(int property, const QVariant &val) :
    _logiOp(None)
{
    _cri1 = QVariant::fromValue(TCriteriaData(property, TSql::Equal, val));
}

/*!
  Constructs a criteria that compares the \a property with the value \a val by the
  operator \a op.
  \sa add(int, TSql::ComparisonOperator, const QVariant &)
*/
TCriteria::TCriteria(int property, TSql::ComparisonOperator op, const QVariant &val) :
    _logiOp(None)
{
    _cri1 = QVariant::fromValue(TCriteriaData(property, op, val));
}

/*!
  Constructs a criteria that compares the \a property with the values \a val1 and
  \a val2 by the operator \a op.
  \sa add(int, TSql::ComparisonOperator, const QVariant &, const QVariant &)
*/
TCriteria::TCriteria(int property, TSql::ComparisonOperator op, const QVariant &val1, const QVariant &val2) :
    _logiOp(None)
{
    _cri1 = QVariant::fromValue(TCriteriaData(property, op, val1, val2));
}

/*!
  Constructs a criteria that compares the \a property with the list \a val by the
  operators \a op1 and \a op2.
  \sa add(int, TSql::ComparisonOperator, TSql::ComparisonOperator, const QVariant &)
*/
TCriteria::TCriteria(int property, TSql::ComparisonOperator op1, TSql::ComparisonOperator op2, const QVariant &val) :
    _logiOp(None)
{
    _cri1 = QVariant::fromValue(TCriteriaData(property, op1, op2, val));
}


/*!
  Constructs a criteria for MongoDB. The \a op must be TMongo::Exists or
  TMongo::NotExists.
*/
TCriteria::TCriteria(int property, TMongo::ComparisonOperator op) :
    _logiOp(None)
{
    _cri1 = QVariant::fromValue(TCriteriaData(property, op));
}


/*!
  Constructs a criteria for MongoDB that compares the \a property with the value
  \a val by the operator \a op.
*/
TCriteria::TCriteria(int property, TMongo::ComparisonOperator op, const QVariant &val) :
    _logiOp(None)
{
    _cri1 = QVariant::fromValue(TCriteriaData(property, op, val));
}

/*!
  Adds a condition without a value by the AND operator. The \a op must be
  TSql::IsNull, TSql::IsNotNull, TSql::IsEmpty or TSql::IsNotEmpty.
*/
TCriteria &TCriteria::add(int property, TSql::ComparisonOperator op)
{
    return add(And, TCriteria(property, op));
}

/*!
  Adds a condition that the \a property is equal to the value \a val by the AND
  operator.
*/
TCriteria &TCriteria::add(int property, const QVariant &val)
{
    return add(And, TCriteria(property, val));
}

/*!
  Adds a condition that compares the \a property with the value \a val by the AND
  operator. The \a op must be one of the following:
  \li TSql::Equal, TSql::NotEqual, TSql::LessThan, TSql::GreaterThan,
  TSql::LessEqual, TSql::GreaterEqual
  \li TSql::Like, TSql::NotLike, TSql::ILike, TSql::NotILike
  \li TSql::In, TSql::NotIn : \a val must be a QVariantList. If it's empty,
  TSql::In matches no object and TSql::NotIn matches all objects.
*/
TCriteria &TCriteria::add(int property, TSql::ComparisonOperator op, const QVariant &val)
{
    return add(And, TCriteria(property, op, val));
}

/*!
  Adds a condition that compares the \a property with the values \a val1 and
  \a val2 by the AND operator. The \a op must be one of the following:
  \li TSql::Between, TSql::NotBetween : the range from \a val1 to \a val2.
  \li TSql::LikeEscape, TSql::NotLikeEscape, TSql::ILikeEscape,
  TSql::NotILikeEscape : \a val1 is the pattern and \a val2 is the escape
  character.
*/
TCriteria &TCriteria::add(int property, TSql::ComparisonOperator op, const QVariant &val1, const QVariant &val2)
{
    return add(And, TCriteria(property, op, val1, val2));
}

/*!
  Adds a condition that compares the \a property with the list \a val, which must
  be a QVariantList, by the AND operator. The \a op2 must be TSql::Any or
  TSql::All.

  \code
  // id >= ANY (10, 20, 50)
  cri.add(BlogObject::Id, TSql::GreaterEqual, TSql::Any, QVariantList {10, 20, 50});
  \endcode
*/
TCriteria &TCriteria::add(int property, TSql::ComparisonOperator op1, TSql::ComparisonOperator op2, const QVariant &val)
{
    return add(And, TCriteria(property, op1, op2, val));
}


/*!
  Adds a condition without a value for MongoDB by the AND operator. The \a op must
  be TMongo::Exists or TMongo::NotExists.
*/
TCriteria &TCriteria::add(int property, TMongo::ComparisonOperator op)
{
    return add(And, TCriteria(property, op));
}

/*!
  Adds a condition for MongoDB that compares the \a property with the value \a val
  by the AND operator.
*/
TCriteria &TCriteria::add(int property, TMongo::ComparisonOperator op, const QVariant &val)
{
    return add(And, TCriteria(property, op, val));
}

/*!
  Combines this criteria with the \a criteria by the AND operator.
*/
TCriteria &TCriteria::add(const TCriteria &criteria)
{
    return add(And, criteria);
}

/*!
  Adds a condition without a value by the OR operator.
  \sa add(int, TSql::ComparisonOperator)
*/
TCriteria &TCriteria::addOr(int property, TSql::ComparisonOperator op)
{
    return add(Or, TCriteria(property, op));
}

/*!
  Adds a condition that the \a property is equal to the value \a val by the OR
  operator.
*/
TCriteria &TCriteria::addOr(int property, const QVariant &val)
{
    return add(Or, TCriteria(property, val));
}

/*!
  Adds a condition that compares the \a property with the value \a val by the OR
  operator.
  \sa add(int, TSql::ComparisonOperator, const QVariant &)
*/
TCriteria &TCriteria::addOr(int property, TSql::ComparisonOperator op, const QVariant &val)
{
    return add(Or, TCriteria(property, op, val));
}

/*!
  Adds a condition that compares the \a property with the values \a val1 and
  \a val2 by the OR operator.
  \sa add(int, TSql::ComparisonOperator, const QVariant &, const QVariant &)
*/
TCriteria &TCriteria::addOr(int property, TSql::ComparisonOperator op, const QVariant &val1, const QVariant &val2)
{
    return add(Or, TCriteria(property, op, val1, val2));
}

/*!
  Adds a condition that compares the \a property with the list \a val by the OR
  operator.
  \sa add(int, TSql::ComparisonOperator, TSql::ComparisonOperator, const QVariant &)
*/
TCriteria &TCriteria::addOr(int property, TSql::ComparisonOperator op1, TSql::ComparisonOperator op2, const QVariant &val)
{
    return add(Or, TCriteria(property, op1, op2, val));
}


/*!
  Adds a condition without a value for MongoDB by the OR operator. The \a op must
  be TMongo::Exists or TMongo::NotExists.
*/
TCriteria &TCriteria::addOr(int property, TMongo::ComparisonOperator op)
{
    return add(Or, TCriteria(property, op));
}

/*!
  Adds a condition for MongoDB that compares the \a property with the value \a val
  by the OR operator.
*/
TCriteria &TCriteria::addOr(int property, TMongo::ComparisonOperator op, const QVariant &val)
{
    return add(Or, TCriteria(property, op, val));
}

/*!
  Combines this criteria with the \a criteria by the OR operator.
*/
TCriteria &TCriteria::addOr(const TCriteria &criteria)
{
    return add(Or, criteria);
}

/*!
  Combines this criteria with the \a criteria by the logical operator \a op.
*/
TCriteria &TCriteria::add(LogicalOperator op, const TCriteria &criteria)
{
    if (_cri1.isNull()) {
        _cri1 = QVariant::fromValue(criteria);
        _logiOp = None;
        _cri2.clear();
    } else {
        if (_logiOp != None) {
            _cri1 = QVariant::fromValue(*this);
        }
        _logiOp = op;
        _cri2 = QVariant::fromValue(criteria);
    }
    return *this;
}

/*!
  Returns the criteria that combines this one and the \a criteria by the AND
  operator.
*/
const TCriteria TCriteria::operator&&(const TCriteria &criteria) const
{
    TCriteria res(*this);
    res.add(criteria);
    return res;
}

/*!
  Returns the criteria that combines this one and the \a criteria by the OR
  operator.
*/
const TCriteria TCriteria::operator||(const TCriteria &criteria) const
{
    TCriteria res(*this);
    res.addOr(criteria);
    return res;
}

/*!
  Returns the criteria that negates the whole of this one. The negation of an empty
  criteria is empty.
*/
const TCriteria TCriteria::operator!() const
{
    if (isEmpty()) {
        return *this;
    }

    // Holds the whole of this criteria, which may be combined or negated
    TCriteria cri;
    cri._cri1 = QVariant::fromValue(*this);
    cri._logiOp = Not;
    return cri;
}

/*!
  Assignment operator.
*/
TCriteria &TCriteria::operator=(const TCriteria &other)
{
    _cri1 = other._cri1;
    _cri2 = other._cri2;
    _logiOp = other._logiOp;
    return *this;
}

/*!
  Returns true if this criteria has no condition; otherwise returns false.
*/
bool TCriteria::isEmpty() const
{
    return _cri1.isNull();
}

/*!
  Removes all conditions.
*/
void TCriteria::clear()
{
    _cri1.clear();
    _logiOp = None;
    _cri2.clear();
}

/*!
  \fn const QVariant &TCriteria::first() const
  This function is for internal use only.
*/

/*!
  \fn const QVariant &TCriteria::second() const
  This function is for internal use only.
*/

/*!
  \fn LogicalOperator TCriteria::logicalOperator() const
  This function is for internal use only.
*/

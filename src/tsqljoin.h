#pragma once
#include <TCriteria>
#include <TGlobal>

/*!
  \class TSqlJoin
  \brief The TSqlJoin class represents a JOIN clause with another table.

  The template parameter is the class of the SQL object of the table to be
  joined.

  \code
  // SELECT t0.* FROM blog t0 INNER JOIN author t1 ON t0.author_id = t1.id
  //   WHERE t1.name = 'foo'
  TSqlORMapper<BlogObject> mapper;
  TSqlJoin<AuthorObject> join(AuthorObject::Id, TCriteria(AuthorObject::Name, "foo"));
  mapper.join(BlogObject::AuthorId, join);
  int count = mapper.find();
  \endcode
  \sa TSqlORMapper::join()
*/


template <class T>
class TSqlJoin {
public:
    TSqlJoin(int joinColumn, const TCriteria &criteria);
    TSqlJoin(TSql::JoinMode joinMode, int joinColumn, const TCriteria &criteria);

    /*!
      Returns the mode of the JOIN.
    */
    TSql::JoinMode joinMode() const { return _mode; }
    /*!
      Returns the index of the column of the table to be joined.
    */
    int joinColumn() const { return _joinColumn; }
    /*!
      Returns the criteria for the table to be joined.
    */
    TCriteria criteria() const { return _criteria; }

private:
    TSql::JoinMode _mode {TSql::InnerJoin};
    int _joinColumn {-1};
    TCriteria _criteria;
};


/*!
  Constructs an INNER JOIN on the column \a joinColumn of the table to be joined,
  with the condition \a criteria for the table.
*/
template <class T>
inline TSqlJoin<T>::TSqlJoin(int joinColumn, const TCriteria &criteria) :
    _mode(TSql::InnerJoin), _joinColumn(joinColumn), _criteria(criteria)
{
}

/*!
  Constructs a JOIN of the \a joinMode on the column \a joinColumn of the table to
  be joined, with the condition \a criteria for the table, which is added to the
  WHERE clause. The \a joinMode is TSql::InnerJoin, TSql::LeftJoin or
  TSql::RightJoin.
*/
template <class T>
inline TSqlJoin<T>::TSqlJoin(TSql::JoinMode joinMode, int joinColumn, const TCriteria &criteria) :
    _mode(joinMode), _joinColumn(joinColumn), _criteria(criteria)
{
}

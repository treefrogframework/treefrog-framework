#pragma once
#include "tsystemglobal.h"
#include <QList>
#include <QMap>
#include <QtSql>
#include <TCriteria>
#include <TCriteriaConverter>
#include <TGlobal>
#include <TSqlJoin>
#include <TSqlObject>
#include <TSqlQuery>

/*!
  \class TAbstractSqlORMapper
  \brief The TAbstractSqlORMapper class is the abstract base class of the class
  TSqlORMapper. Internal use only.
  \sa TSqlORMapper
*/

class TAbstractSqlORMapper : public QSqlTableModel {
public:
    TAbstractSqlORMapper(const QSqlDatabase &db) : QSqlTableModel(nullptr, db) {}
    virtual ~TAbstractSqlORMapper() {}

    virtual void setLimit(int limit) = 0;
    virtual void setOffset(int offset) = 0;
    virtual void setSortOrder(int column, Tf::SortOrder order = Tf::AscendingOrder) = 0;
    virtual void setSortOrder(const QString &column, Tf::SortOrder order = Tf::AscendingOrder) = 0;
    virtual void reset() = 0;

    virtual int find(const TCriteria &cri = TCriteria()) = 0;
    virtual int findBy(int column, const QVariant &value) = 0;
    virtual int findIn(int column, const QVariantList &values) = 0;

    virtual int findCount(const TCriteria &cri = TCriteria()) = 0;
    virtual int findCountBy(int column, const QVariant &value) = 0;
    virtual int updateAll(const TCriteria &cri, int column, const QVariant &value) = 0;
    virtual int updateAll(const TCriteria &cri, const QMap<int, QVariant> &values) = 0;
    virtual int removeAll(const TCriteria &cri = TCriteria()) = 0;
};


/*!
  \class TSqlORMapper
  \brief The TSqlORMapper class is a template class that retrieves, updates and
  deletes rows of a table as objects of TSqlObject.

  The template parameter is a subclass of TSqlObject, such as BlogObject. The
  columns are specified by the enum of the class.

  \code
  // SELECT * FROM blog WHERE title LIKE 'Qt%' ORDER BY created_at DESC LIMIT 20
  TSqlORMapper<BlogObject> mapper;
  mapper.orderBy(BlogObject::CreatedAt, Tf::DescendingOrder).limit(20);
  int count = mapper.find(TCriteria(BlogObject::Title, TSql::Like, "Qt%"));
  for (const auto &obj : mapper) {
      tDebug() << obj.id << obj.title;
  }

  // The first one only
  BlogObject obj = mapper.findFirst(TCriteria(BlogObject::Id, 10));
  if (!obj.isNull()) {
      // Found
  }
  \endcode

  The sort order, the limit, the offset and the join remain after a query; call
  reset() before executing another query with other conditions.
  \sa TSqlObject, TCriteria, TSqlJoin, tfGetModelListByCriteria()
*/

template <class T>
class TSqlORMapper : public TAbstractSqlORMapper {
public:
    TSqlORMapper();
    virtual ~TSqlORMapper();

    // Method chaining
    TSqlORMapper<T> &limit(int limit);
    TSqlORMapper<T> &offset(int offset);
    TSqlORMapper<T> &orderBy(int column, Tf::SortOrder order = Tf::AscendingOrder);
    TSqlORMapper<T> &orderBy(const QString &column, Tf::SortOrder order = Tf::AscendingOrder);
    template <class C>
    TSqlORMapper<T> &join(int column, const TSqlJoin<C> &join);

    void setLimit(int limit);
    void setOffset(int offset);
    void setSortOrder(int column, Tf::SortOrder order = Tf::AscendingOrder);
    void setSortOrder(const QString &column, Tf::SortOrder order = Tf::AscendingOrder);
    template <class C>
    void setJoin(int column, const TSqlJoin<C> &join);
    void reset();

    T findFirst(const TCriteria &cri = TCriteria());
    T findFirstBy(int column, const QVariant &value);
    T findByPrimaryKey(const QVariant &pk);
    int find(const TCriteria &cri = TCriteria());
    int findBy(int column, const QVariant &value);
    int findIn(int column, const QVariantList &values);
    int rowCount() const;
    T first() const;
    T last() const;
    T value(int i) const;

    int findCount(const TCriteria &cri = TCriteria());
    int findCountBy(int column, const QVariant &value);
    int updateAll(const TCriteria &cri, int column, const QVariant &value);
    int updateAll(const TCriteria &cri, const QMap<int, QVariant> &values);
    int removeAll(const TCriteria &cri = TCriteria());

    class ConstIterator;
    /*!
      Returns an iterator to the first object of the retrieved ones.
    */
    inline ConstIterator begin() const { return ConstIterator(this, 0); }
    /*!
      Returns an iterator to the end of the retrieved objects.
    */
    inline ConstIterator end() const { return ConstIterator(this, rowCount()); }

    /*!
      The ConstIterator class is a const iterator for the objects retrieved by
      TSqlORMapper::find(). It is used by the range-based for loop.
    */
    class ConstIterator {
    public:
        const TSqlORMapper<T> *m {nullptr};
        int it {0};

        inline ConstIterator() {}
        inline ConstIterator(const ConstIterator &o) :
            m(o.m), it(o.it) {}
        inline ConstIterator &operator=(const ConstIterator &o)
        {
            m = o.m;
            it = o.it;
            return *this;
        }
        inline const T operator*() const { return m->value(it); }
        inline bool operator==(const ConstIterator &o) const { return m == o.m && it == o.it; }
        inline bool operator!=(const ConstIterator &o) const { return m != o.m || it != o.it; }
        inline ConstIterator &operator++()
        {
            it = std::min(it + 1, m->rowCount());
            return *this;
        }
        inline ConstIterator operator++(int)
        {
            int i = it;
            it = std::min(it + 1, m->rowCount());
            return ConstIterator(m, i);
        }
        inline ConstIterator &operator--()
        {
            --it;
            return *this;
        }
        inline ConstIterator operator--(int)
        {
            int i = it--;
            return ConstIterator(m, i);
        }

    private:
        inline ConstIterator(const TSqlORMapper<T> *mapper, int i) :
            m(mapper), it(i) {}
        friend class TSqlORMapper;
    };

protected:
    void setFilter(const QString &filter);
    QString orderBy() const;
    virtual QString orderByClause() const { return QString(); }
    virtual void clear();
    virtual QString selectStatement() const;
    virtual int rowCount(const QModelIndex &parent) const;

private:
    QString _queryFilter;
    QList<QPair<QString, Tf::SortOrder>> _sortColumns;
    int _queryLimit {0};
    int _queryOffset {0};
    int _joinCount {0};
    QStringList _joinClauses;
    QStringList _joinWhereClauses;

    T_DISABLE_COPY(TSqlORMapper)
    T_DISABLE_MOVE(TSqlORMapper)
};

/*!
  Constructs a mapper for the table of the class \a T, using the database of the
  current context.
*/
template <class T>
inline TSqlORMapper<T>::TSqlORMapper() :
    TAbstractSqlORMapper(Tf::currentSqlDatabase(T().databaseId()).sqlDatabase())
{
    setTable(T().tableName());
}

/*!
  Destructor.
*/
template <class T>
inline TSqlORMapper<T>::~TSqlORMapper()
{
}

/*!
  Returns the first object that meets the criteria \a cri. If there is no such
  row, a null object is returned, for which isNull() returns true.
*/
template <class T>
inline T TSqlORMapper<T>::findFirst(const TCriteria &cri)
{
    if (!cri.isEmpty()) {
        TCriteriaConverter<T> conv(cri, database(), QStringLiteral("t0"));
        setFilter(conv.toString());
    } else {
        setFilter(QString());
    }

    QElapsedTimer time;
    time.start();
    int oldLimit = _queryLimit;
    _queryLimit = 1;
    bool ret = select();
    Tf::writeQueryLog(query().lastQuery(), ret, lastError(), time.elapsed());
    _queryLimit = oldLimit;

    //tSystemDebug("findFirst() rowCount: {}", rowCount());
    return first();
}

/*!
  Returns the first object whose \a column is equal to the \a value. If there is no
  such row, a null object is returned.
*/
template <class T>
inline T TSqlORMapper<T>::findFirstBy(int column, const QVariant &value)
{
    return findFirst(TCriteria(column, value));
}

/*!
  Returns the object whose primary key is equal to \a pk. If there is no such row,
  a null object is returned.
*/
template <class T>
inline T TSqlORMapper<T>::findByPrimaryKey(const QVariant &pk)
{
    int idx = T().primaryKeyIndex();
    if (idx < 0) {
        tSystemDebug("Primary key not found, table name: {}", T().tableName());
        return T();
    }

    return findFirst(TCriteria(idx, pk));
}

/*!
  Retrieves the objects that meet the criteria \a cri and returns the number of
  them, or -1 if an error occurs. If \a cri is empty, all rows are retrieved. The
  objects can be read by a range-based for loop, value() or TSqlORMapperIterator.
  \sa setLimit(), setOffset(), setSortOrder()
*/
template <class T>
inline int TSqlORMapper<T>::find(const TCriteria &cri)
{
    if (!cri.isEmpty()) {
        TCriteriaConverter<T> conv(cri, database(), QStringLiteral("t0"));
        setFilter(conv.toString());
    } else {
        setFilter(QString());
    }

    QElapsedTimer time;
    time.start();
    bool ret = select();
    while (canFetchMore()) {  // For SQLite, not report back the size of a query
        fetchMore();
    }
    Tf::writeQueryLog(query().lastQuery(), ret, lastError(), time.elapsed());
    //tSystemDebug("find() rowCount: {}", rowCount());
    return ret ? rowCount() : -1;
}

/*!
  Retrieves the objects whose \a column is equal to the \a value and returns the
  number of them, or -1 if an error occurs.
  \sa find()
*/
template <class T>
inline int TSqlORMapper<T>::findBy(int column, const QVariant &value)
{
    return find(TCriteria(column, value));
}

/*!
  Retrieves the objects whose \a column is equal to one of the \a values and returns
  the number of them, or -1 if an error occurs.
  \sa find()
*/
template <class T>
inline int TSqlORMapper<T>::findIn(int column, const QVariantList &values)
{
    return find(TCriteria(column, TSql::In, values));
}

/*!
  Returns the number of the objects retrieved by the last query.
*/
template <class T>
inline int TSqlORMapper<T>::rowCount() const
{
    return QSqlTableModel::rowCount();
}

/*!
  Returns the number of the objects retrieved by the last query. Internal use
  only.
*/
template <class T>
inline int TSqlORMapper<T>::rowCount(const QModelIndex &parent) const
{
    return QSqlTableModel::rowCount(parent);
}

/*!
  Returns the first object retrieved by find(), or a null object if there is none.
*/
template <class T>
inline T TSqlORMapper<T>::first() const
{
    return value(0);
}

/*!
  Returns the last object retrieved by find(), or a null object if there is none.
*/
template <class T>
inline T TSqlORMapper<T>::last() const
{
    return value(rowCount() - 1);
}

/*!
  Returns the object at the index \a i of the ones retrieved by find(). If \a i is
  out of range, a null object is returned.
*/
template <class T>
inline T TSqlORMapper<T>::value(int i) const
{
    T rec;
    if (i >= 0 && i < rowCount()) {
        rec.setRecord(record(i), QSqlError());
    } else {
        tSystemDebug("no such record, index: {}  rowCount:{}", i, rowCount());
    }
    return rec;
}

/*!
  Sets the maximum number of rows to be retrieved to \a limit. If it is 0 or
  negative, there is no limit.
*/
template <class T>
inline void TSqlORMapper<T>::setLimit(int limit)
{
    _queryLimit = limit;
}

/*!
  Sets the number of rows to be skipped to \a offset. Some databases, such as MySQL
  and SQLite, require setLimit() with it.
*/
template <class T>
inline void TSqlORMapper<T>::setOffset(int offset)
{
    _queryOffset = offset;
}

/*!
  Adds the \a column to the sort keys with the \a order. If this is called
  multiple times, the rows are sorted by the first column, then by the second one
  and so on.
*/
template <class T>
inline void TSqlORMapper<T>::setSortOrder(int column, Tf::SortOrder order)
{
    if (column >= 0) {
        QString columnName = TCriteriaConverter<T>::getPropertyName(column, QSqlTableModel::database().driver());
        if (!columnName.isEmpty()) {
            _sortColumns << qMakePair(columnName, order);
        }
    }
}

/*!
  This is an overloaded function. The \a column is the name of the column. If there
  is no such column, it is ignored with a warning message.
*/
template <class T>
inline void TSqlORMapper<T>::setSortOrder(const QString &column, Tf::SortOrder order)
{
    if (!column.isEmpty()) {
        T obj;
        if (obj.propertyNames().contains(column, Qt::CaseInsensitive)) {
            _sortColumns << qMakePair(column, order);
        } else {
            Tf::warn("Unable to set sort order : '{}' column not found in '{}' table",
                column, obj.tableName());
        }
    }
}

/*!
  Sets the maximum number of rows to be retrieved to \a l and returns a reference to
  this object.
  \sa setLimit()
*/
template <class T>
inline TSqlORMapper<T> &TSqlORMapper<T>::limit(int l)
{
    setLimit(l);
    return *this;
}

/*!
  Sets the number of rows to be skipped to \a o and returns a reference to this
  object.
  \sa setOffset()
*/
template <class T>
inline TSqlORMapper<T> &TSqlORMapper<T>::offset(int o)
{
    setOffset(o);
    return *this;
}

/*!
  Adds the \a column to the sort keys with the \a order and returns a reference to
  this object.
  \sa setSortOrder()
*/
template <class T>
inline TSqlORMapper<T> &TSqlORMapper<T>::orderBy(int column, Tf::SortOrder order)
{
    setSortOrder(column, order);
    return *this;
}

/*!
  This is an overloaded function. The \a column is the name of the column.
  \sa setSortOrder()
*/
template <class T>
inline TSqlORMapper<T> &TSqlORMapper<T>::orderBy(const QString &column, Tf::SortOrder order)
{
    setSortOrder(column, order);
    return *this;
}

/*!
  Sets the current filter to \a filter.
  The filter is a SQL WHERE clause without the keyword WHERE (for example,
  name='Hanako'). The filter will be applied the next time a query is
  executed.
*/
template <class T>
inline void TSqlORMapper<T>::setFilter(const QString &filter)
{
    _queryFilter = filter;
}

/*!
  Returns a SELECT statement generated from the specified parameters.
  This function is for internal use only.
*/
template <class T>
inline QString TSqlORMapper<T>::selectStatement() const
{
    QString query;
    bool joinFlag = !_joinClauses.isEmpty();
    bool valid = false;
    auto rec = record();

    query.reserve(1024);
    query += QLatin1String("SELECT ");

    for (int i = 0; i < rec.count(); ++i) {
        if (rec.isGenerated(i)) {
            if (joinFlag) {
                query += QLatin1String("t0.");
            }
            query += TSqlQuery::escapeIdentifier(rec.fieldName(i), QSqlDriver::FieldName, database().driver());
            query += QLatin1Char(',');
            valid = true;
        }
    }

    if (Q_UNLIKELY(!valid)) {
        return QString();
    }

    query.chop(1);
    query += QLatin1String(" FROM ");
    query += TSqlQuery::escapeIdentifier(tableName(), QSqlDriver::TableName, database().driver());
    query += QLatin1String(" t0");  // alias needed

    if (joinFlag) {
        for (auto &join : (const QStringList &)_joinClauses) {
            query += join;
        }
    }

    QString filter = _queryFilter;
    if (!_joinWhereClauses.isEmpty()) {
        for (auto &wh : (const QStringList &)_joinWhereClauses) {
            if (!filter.isEmpty()) {
                filter += QLatin1String(" AND ");
            }
            filter += wh;
        }
    }

    if (Q_LIKELY(!filter.isEmpty())) {
        query.append(QLatin1String(" WHERE ")).append(filter);
    }

    QString orderby = orderBy();
    if (!orderby.isEmpty()) {
        query.append(orderby);
    }

    if (_queryLimit > 0) {
        query.append(QLatin1String(" LIMIT ")).append(QString::number(_queryLimit));
    }

    if (_queryOffset > 0) {
        query.append(QLatin1String(" OFFSET ")).append(QString::number(_queryOffset));
    }

    return query;
}

/*!
  Returns the number of the rows that meet the criteria \a cri, or -1 if an error
  occurs. The rows themselves aren't retrieved. Note that the limit and the offset
  are also applied if they are set.
*/
template <class T>
inline int TSqlORMapper<T>::findCount(const TCriteria &cri)
{
    if (!cri.isEmpty()) {
        TCriteriaConverter<T> conv(cri, database(), "t0");
        setFilter(conv.toString());
    } else {
        setFilter(QString());
    }

    QString query;
    query.reserve(1024);
    query += QLatin1String("SELECT COUNT(*) FROM (");
    query += selectStatement();
    query += QLatin1String(") t");

    int cnt = -1;
    TSqlQuery q(database());
    bool res = q.exec(query);
    if (res) {
        q.next();
        cnt = q.value(0).toInt();
    }
    return cnt;
}

/*!
  Returns the number of the rows whose \a column is equal to the \a value, or -1 if
  an error occurs.
*/
template <class T>
inline int TSqlORMapper<T>::findCountBy(int column, const QVariant &value)
{
    return findCount(TCriteria(column, value));
}

/*!
  Updates all rows that meet the criteria \a cri with the \a values, whose keys are
  the indexes of the columns, by one query. The column updated_at or modified_at is
  also updated if it exists. Returns the number of the updated rows, or -1 if an
  error occurs. If \a cri is empty, all rows of the table are updated.

  \code
  QMap<int, QVariant> values;
  values.insert(BlogObject::Title, "No title");
  mapper.updateAll(TCriteria(BlogObject::Title, TSql::IsEmpty), values);
  \endcode
*/
template <class T>
int TSqlORMapper<T>::updateAll(const TCriteria &cri, const QMap<int, QVariant> &values)
{
    static const QByteArray UpdatedAt("updated_at");
    static const QByteArray ModifiedAt("modified_at");

    QString upd;  // UPDATE Statement
    upd.reserve(256);
    upd.append(QLatin1String("UPDATE ")).append(tableName()).append(QLatin1String(" SET "));

    QSqlDatabase db = database();
    TCriteriaConverter<T> conv(cri, db);
    QString where = conv.toString();

    if (values.isEmpty()) {
        tSystemError("Update Parameter Error");
        return -1;
    }

    const QMetaType datetimeMetaType(QMetaType::QDateTime);
    T obj;

    for (int i = obj.metaObject()->propertyOffset(); i < obj.metaObject()->propertyCount(); ++i) {
        const char *propName = obj.metaObject()->property(i).name();
        QByteArray prop = QByteArray(propName).toLower();
        if (prop == UpdatedAt || prop == ModifiedAt) {
            upd += TSqlQuery::escapeIdentifier(QLatin1String(propName), QSqlDriver::FieldName, db.driver());
            upd += QLatin1Char('=');
            upd += TSqlQuery::formatValue(QDateTime::currentDateTime(), datetimeMetaType, db);
            upd += QLatin1Char(',');
            break;
        }
    }

    auto it = values.begin();
    while (true) {
        upd += conv.propertyName(it.key(), db.driver());
        upd += QLatin1Char('=');
        upd += TSqlQuery::formatValue(it.value(), conv.variantType(it.key()), db);

        if (++it == values.end()) {
            break;
        }
        upd += QLatin1Char(',');
    }

    if (!where.isEmpty()) {
        upd.append(QLatin1String(" WHERE ")).append(where);
    }

    TSqlQuery sqlQuery(db);
    bool res = sqlQuery.exec(upd);
    return res ? sqlQuery.numRowsAffected() : -1;
}

/*!
  Updates the \a column of all rows that meet the criteria \a cri to the \a value by
  one query. Returns the number of the updated rows, or -1 if an error occurs.
*/
template <class T>
inline int TSqlORMapper<T>::updateAll(const TCriteria &cri, int column, const QVariant &value)
{
    QMap<int, QVariant> map;
    map.insert(column, value);
    return updateAll(cri, map);
}

/*!
  Deletes all rows that meet the criteria \a cri by one query. Returns the number of
  the deleted rows, or -1 if an error occurs.
  \warning If \a cri is empty, all rows of the table are deleted.
*/
template <class T>
inline int TSqlORMapper<T>::removeAll(const TCriteria &cri)
{
    QSqlDatabase db = database();
    QString del = db.driver()->sqlStatement(QSqlDriver::DeleteStatement,
        T().tableName(), QSqlRecord(), false);
    TCriteriaConverter<T> conv(cri, db);
    QString where = conv.toString();

    if (del.isEmpty()) {
        tSystemError("Statement Error");
        return -1;
    }
    if (!where.isEmpty()) {
        del.append(QLatin1String(" WHERE ")).append(where);
    }

    TSqlQuery sqlQuery(db);
    bool res = sqlQuery.exec(del);
    return res ? sqlQuery.numRowsAffected() : -1;
}

/*!
  Joins the table of the class \a C, whose conditions are defined in \a join, on the
  \a column of this table. The joined table is used only for the conditions; its
  columns aren't retrieved.
  \sa TSqlJoin
*/
template <class T>
template <class C>
inline void TSqlORMapper<T>::setJoin(int column, const TSqlJoin<C> &join)
{
    if (column < 0 || join.joinColumn() < 0) {
        return;
    }

    QString clause;

    switch (join.joinMode()) {
    case TSql::InnerJoin:
        clause = QLatin1String(" INNER JOIN ");
        break;

    case TSql::LeftJoin:
        clause = QLatin1String(" LEFT OUTER JOIN ");
        break;

    case TSql::RightJoin:
        clause = QLatin1String(" RIGHT OUTER JOIN ");
        break;

    default:
        break;
    }

    int joinCount = _joinClauses.count();
    QString alias = QLatin1Char('t') + QString::number(joinCount + 1);
    QSqlDatabase db = database();

    clause += C().tableName();
    clause += QLatin1Char(' ');
    clause += alias;
    clause += QLatin1String(" ON ");
    clause += TCriteriaConverter<T>::getPropertyName(column, db.driver(), "t0");
    clause += QLatin1Char('=');
    clause += TCriteriaConverter<C>::getPropertyName(join.joinColumn(), db.driver(), alias);
    _joinClauses << clause;

    if (!join.criteria().isEmpty()) {
        TCriteriaConverter<C> conv(join.criteria(), db, alias);
        _joinWhereClauses << conv.toString();
    }
}

/*!
  Joins the table of the class \a C, whose conditions are defined in \a j, and
  returns a reference to this object.
  \sa setJoin()
*/
template <class T>
template <class C>
inline TSqlORMapper<T> &TSqlORMapper<T>::join(int column, const TSqlJoin<C> &j)
{
    setJoin(column, j);
    return *this;
}

/*!
  Clears the criteria, the sort order, the limit, the offset, the joins and the
  retrieved objects.
*/
template <class T>
inline void TSqlORMapper<T>::reset()
{
    setTable(tableName());
}

/*!
  Clears the internal state. Internal use only; use reset() instead.
*/
template <class T>
inline void TSqlORMapper<T>::clear()
{
    QSqlTableModel::clear();
    _queryFilter.clear();
    _sortColumns.clear();
    _queryLimit = 0;
    _queryOffset = 0;
    _joinCount = 0;
    _joinClauses.clear();
    _joinWhereClauses.clear();

    // Don't call the setTable() here,
    // or it causes a segmentation fault.
}

/*!
  Returns the ORDER BY clause generated from the sort keys.
*/
template <class T>
inline QString TSqlORMapper<T>::orderBy() const
{
    QString str;

    if (!_sortColumns.isEmpty()) {
        str.reserve(64);
        str += QLatin1String(" ORDER BY ");
        for (auto &p : _sortColumns) {
            str += QLatin1String("t0.");
            str += TSqlQuery::escapeIdentifier(p.first, QSqlDriver::FieldName, database().driver());
            str += (p.second == Tf::AscendingOrder) ? QLatin1String(" ASC,") : QLatin1String(" DESC,");
        }
        str.chop(1);
    }
    return str;
}


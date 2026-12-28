#pragma once
#include <QVariant>
#include <TCriteria>
#include <TCriteriaMongoConverter>
#include <TMongoObject>
#include <TMongoQuery>

/*!
  \class TMongoODMapper
  \brief The TMongoODMapper class is a template class that retrieves, updates and
  removes documents of MongoDB as objects of TMongoObject.

  The template parameter is a subclass of TMongoObject. The fields are specified by
  the enum of the class.

  \code
  TMongoODMapper<BlogObject> mapper;
  mapper.orderBy(BlogObject::CreatedAt, Tf::DescendingOrder).limit(20);
  if (mapper.find(TCriteria(BlogObject::Title, "Hello"))) {
      while (mapper.next()) {
          BlogObject obj = mapper.value();
      }
  }
  \endcode
  \sa TMongoObject, TCriteria, TMongoQuery, tfGetModelListByMongoCriteria()
*/


template <class T>
class TMongoODMapper : protected TMongoQuery {
public:
    TMongoODMapper();
    virtual ~TMongoODMapper();

    // Method chaining
    TMongoODMapper<T> &limit(int limit);
    TMongoODMapper<T> &offset(int offset);
    TMongoODMapper<T> &orderBy(int column, Tf::SortOrder order = Tf::AscendingOrder);
    TMongoODMapper<T> &orderBy(const QString &column, Tf::SortOrder order = Tf::AscendingOrder);

    void setLimit(int limit);
    void setOffset(int offset);
    void setSortOrder(int column, Tf::SortOrder order = Tf::AscendingOrder);
    void setSortOrder(const QString &column, Tf::SortOrder order = Tf::AscendingOrder);

    T findOne(const TCriteria &cri = TCriteria());
    /*!
      Equivalent to findOne().
    */
    T findFirst(const TCriteria &cri = TCriteria()) { return findOne(cri); }
    T findFirstBy(int column, const QVariant &value);
    T findByObjectId(const QString &id);
    bool find(const TCriteria &cri = TCriteria());
    bool findBy(int column, const QVariant &value);
    bool findIn(int column, const QVariantList &values);
    bool next();
    T value() const;

    int findCount(const TCriteria &cri = TCriteria());
    int findCountBy(int column, const QVariant &value);
    int updateAll(const TCriteria &cri, int column, const QVariant &value);
    int updateAll(const TCriteria &cri, const QMap<int, QVariant> &values);
    int removeAll(const TCriteria &cri = TCriteria());

private:
    QString _sortColumn;
    Tf::SortOrder _sortOrder;

    T_DISABLE_COPY(TMongoODMapper)
    T_DISABLE_MOVE(TMongoODMapper)
};


/*!
  Constructor.
*/
template <class T>
inline TMongoODMapper<T>::TMongoODMapper() :
    TMongoQuery(T().collectionName()), _sortColumn(), _sortOrder(Tf::AscendingOrder)
{
}

/*!
  Destructor.
*/
template <class T>
inline TMongoODMapper<T>::~TMongoODMapper()
{
}

/*!
  Sets the maximum number of documents retrieved by find() to \a limit. If it is 0,
  there is no limit.
*/
template <class T>
inline void TMongoODMapper<T>::setLimit(int limit)
{
    TMongoQuery::setLimit(limit);
}


/*!
  Sets the number of documents to be skipped by find() to \a offset.
*/
template <class T>
inline void TMongoODMapper<T>::setOffset(int offset)
{
    TMongoQuery::setOffset(offset);
}


/*!
  Sets the sort key to the \a column with the \a order. Only one sort key can be set;
  the previous one is overwritten.
*/
template <class T>
inline void TMongoODMapper<T>::setSortOrder(int column, Tf::SortOrder order)
{
    if (column >= 0) {
        _sortColumn = TCriteriaMongoConverter<T>::propertyName(column);
        _sortOrder = order;
    }
}


/*!
  This is an overloaded function. The \a column is the name of the field. If there is
  no such field, it is ignored with a warning message.
*/
template <class T>
inline void TMongoODMapper<T>::setSortOrder(const QString &column, Tf::SortOrder order)
{
    if (!column.isEmpty()) {
        T obj;
        if (obj.propertyNames().contains(column, Qt::CaseSensitive)) {
            _sortColumn = column;
            _sortOrder = order;
        } else {
            Tf::warn("Unable to set sort order : '{}' field not found in '{}' collection",
                qUtf8Printable(column), qUtf8Printable(obj.collectionName()));
        }
    }
}


/*!
  Sets the maximum number of documents to \a l and returns a reference to this object.
  \sa setLimit()
*/
template <class T>
TMongoODMapper<T> &TMongoODMapper<T>::limit(int l)
{
    setLimit(l);
    return *this;
}


/*!
  Sets the number of documents to be skipped to \a o and returns a reference to this
  object.
  \sa setOffset()
*/
template <class T>
inline TMongoODMapper<T> &TMongoODMapper<T>::offset(int o)
{
    setOffset(o);
    return *this;
}


/*!
  Sets the sort key to the \a column with the \a order and returns a reference to this
  object.
  \sa setSortOrder()
*/
template <class T>
inline TMongoODMapper<T> &TMongoODMapper<T>::orderBy(int column, Tf::SortOrder order)
{
    setSortOrder(column, order);
    return *this;
}


/*!
  This is an overloaded function. The \a column is the name of the field.
  \sa setSortOrder()
*/
template <class T>
inline TMongoODMapper<T> &TMongoODMapper<T>::orderBy(const QString &column, Tf::SortOrder order)
{
    setSortOrder(column, order);
    return *this;
}


/*!
  Returns the first object that meets the \a criteria. The sort order isn't applied.
  If there is no such document, a null object is returned.
*/
template <class T>
inline T TMongoODMapper<T>::findOne(const TCriteria &criteria)
{
    T t;
    QVariantMap doc = TMongoQuery::findOne(TCriteriaMongoConverter<T>(criteria).toVariantMap());
    if (!doc.isEmpty()) {
        t.setBsonData(doc);
    }
    return t;
}


/*!
  Returns the first object whose \a column is equal to the \a value. If there is no
  such document, a null object is returned.
*/
template <class T>
inline T TMongoODMapper<T>::findFirstBy(int column, const QVariant &value)
{
    T t;
    TCriteria cri(column, value);
    QVariantMap doc = TMongoQuery::findOne(TCriteriaMongoConverter<T>(cri).toVariantMap());
    if (!doc.isEmpty()) {
        t.setBsonData(doc);
    }
    return t;
}


/*!
  Returns the object whose ObjectID is \a id. If there is no such document, a null
  object is returned.
*/
template <class T>
inline T TMongoODMapper<T>::findByObjectId(const QString &id)
{
    T t;
    QVariantMap doc = TMongoQuery::findById(id);
    if (!doc.isEmpty()) {
        t.setBsonData(doc);
    }
    return t;
}


/*!
  Finds the objects that meet the \a criteria. If \a criteria is empty, all documents
  are retrieved. Returns true if successful; otherwise returns false. Read the objects
  by next() and value().
*/
template <class T>
inline bool TMongoODMapper<T>::find(const TCriteria &criteria)
{
    QVariantMap order;
    if (!_sortColumn.isEmpty()) {
        order.insert(_sortColumn, ((_sortOrder == Tf::AscendingOrder) ? 1 : -1));
    }

    return TMongoQuery::find(TCriteriaMongoConverter<T>(criteria).toVariantMap(), order);
}


/*!
  Finds the objects whose \a column is equal to the \a value. Returns true if
  successful; otherwise returns false.
  \sa find()
*/
template <class T>
inline bool TMongoODMapper<T>::findBy(int column, const QVariant &value)
{
    return find(TCriteria(column, value));
}


/*!
  Finds the objects whose \a column is equal to one of the \a values. Returns true if
  successful; otherwise returns false.
  \sa find()
*/
template <class T>
inline bool TMongoODMapper<T>::findIn(int column, const QVariantList &values)
{
    return find(TCriteria(column, TMongo::In, values));
}


/*!
  Advances to the next object of the result. Returns true if there is one; otherwise
  returns false. Call this before reading the first object.
*/
template <class T>
inline bool TMongoODMapper<T>::next()
{
    return TMongoQuery::next();
}


/*!
  Returns the current object.
*/
template <class T>
inline T TMongoODMapper<T>::value() const
{
    T t;
    QVariantMap doc = TMongoQuery::value();
    if (!doc.isEmpty()) {
        t.setBsonData(doc);
    }
    return t;
}


/*!
  Returns the number of the documents that meet the \a criteria, or -1 if an error
  occurs.
*/
template <class T>
inline int TMongoODMapper<T>::findCount(const TCriteria &criteria)
{
    return TMongoQuery::count(TCriteriaMongoConverter<T>(criteria).toVariantMap());
}


/*!
  Returns the number of the documents whose \a column is equal to the \a value, or -1
  if an error occurs.
*/
template <class T>
inline int TMongoODMapper<T>::findCountBy(int column, const QVariant &value)
{
    return findCount(TCriteria(column, value));
}


// template <class T>
// inline QList<T> TMongoODMapper<T>::findAll(const TCriteria &cri)
// {
//     QList<T> lst;
//     int cnt = find(cri);
//     tSystemDebug("Mongo documents count: {}", cnt);

//     if (cnt > 0) {
//         while (next()) {
//             lst << value();
//         }
//     }
//     return lst;
// }


// template <class T>
// inline QList<T> TMongoODMapper<T>::findAllBy(int column, QVariant value)
// {
//     return findAll(TCriteria(column, value));
// }


// template <class T>
// inline QList<T> TMongoODMapper<T>::findAllIn(int column, const QVariantList &values)
// {
//     return findAll(TCriteria(column, TMongo::In, values));
// }


/*!
  Updates the \a column of all documents that meet the criteria \a cri to the
  \a value. Returns the number of the modified documents, or -1 if an error occurs.
*/
template <class T>
inline int TMongoODMapper<T>::updateAll(const TCriteria &cri, int column, const QVariant &value)
{
    QString s = TCriteriaMongoConverter<T>::propertyName(column);
    if (s.isEmpty())
        return -1;

    QVariantMap doc;
    doc.insert(s, value);
    return TMongoQuery::updateMulti(TCriteriaMongoConverter<T>(cri).toVariantMap(), doc);
}


/*!
  Updates all documents that meet the criteria \a cri with the \a values, whose keys
  are the indexes of the fields. Returns the number of the modified documents, or -1 if
  an error occurs.
*/
template <class T>
inline int TMongoODMapper<T>::updateAll(const TCriteria &cri, const QMap<int, QVariant> &values)
{
    QVariantMap doc;

    for (auto it = values.begin(); it != values.end(); ++it) {
        QString s = TCriteriaMongoConverter<T>::propertyName(it.key());
        if (!s.isEmpty()) {
            doc.insert(s, it.value());
        }
    }

    return TMongoQuery::updateMulti(TCriteriaMongoConverter<T>(cri).toVariantMap(), doc);
}


/*!
  Removes all documents that meet the \a criteria. Returns the number of the removed
  documents, or -1 if an error occurs.
  \warning If \a criteria is empty, all documents of the collection are removed.
*/
template <class T>
inline int TMongoODMapper<T>::removeAll(const TCriteria &criteria)
{
    return TMongoQuery::remove(TCriteriaMongoConverter<T>(criteria).toVariantMap());
}


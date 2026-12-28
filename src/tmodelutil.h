#pragma once
#include <QList>
#include <TCriteria>
#include <TCriteriaConverter>
#include <TMongoODMapper>
#include <TSqlORMapper>
#include <TSqlORMapperIterator>


/*!
  Returns the list of the models that meet the criteria \a cri. \a T is the
  class of the model and \a S is the class of the SQL object, i.e. a subclass of
  TSqlObject. The list is sorted by the pairs of the column name and the order
  \a sortColumns. If \a limit is greater than 0, the number of models is
  limited to it, and the first \a offset rows are skipped.

  \code
  QList<Blog> Blog::getRecent()
  {
      TCriteria cri(BlogObject::Title, TSql::Like, "Qt%");
      return tfGetModelListByCriteria<Blog, BlogObject>(cri, BlogObject::CreatedAt, Tf::DescendingOrder, 20);
  }
  \endcode
  \sa TCriteria, TSqlORMapper
*/
template <class T, class S>
inline QList<T> tfGetModelListByCriteria(const TCriteria &cri, const QList<QPair<QString, Tf::SortOrder>> &sortColumns, int limit = 0, int offset = 0)
{
    TSqlORMapper<S> mapper;
    if (!sortColumns.isEmpty()) {
        for (auto &p : sortColumns) {
            if (!p.first.isEmpty()) {
                mapper.setSortOrder(p.first, p.second);
            }
        }
    }
    if (limit > 0) {
        mapper.setLimit(limit);
    }
    if (offset > 0) {
        mapper.setOffset(offset);
    }
    QList<T> list;
    int count = mapper.find(cri);
    if (count > 0) {
        list.reserve(count);
        for (auto &o : mapper) {
            list << T(o);
        }
    }
    return list;
}

/*!
  This is an overloaded function. The columns to be sorted are specified by the
  property indexes of \a S, such as BlogObject::CreatedAt.
*/
template <class T, class S>
inline QList<T> tfGetModelListByCriteria(const TCriteria &cri, const QList<QPair<int, Tf::SortOrder>> &sortColumns, int limit = 0, int offset = 0)
{
    QList<QPair<QString, Tf::SortOrder>> sorts;

    for (auto &p : sortColumns) {
        QString columnName = TCriteriaConverter<S>::getPropertyName(p.first, nullptr);
        if (!columnName.isEmpty()) {
            sorts << qMakePair(columnName, p.second);
        }
    }
    return tfGetModelListByCriteria<T, S>(cri, sorts, limit, offset);
}

/*!
  This is an overloaded function. The list is sorted by the property index
  \a sortColumn of \a S, such as BlogObject::CreatedAt, in the \a order.
*/
template <class T, class S>
inline QList<T> tfGetModelListByCriteria(const TCriteria &cri, int sortColumn, Tf::SortOrder order, int limit = 0, int offset = 0)
{
    QList<QPair<int, Tf::SortOrder>> sortColumns = {qMakePair(sortColumn, order)};
    return tfGetModelListByCriteria<T, S>(cri, sortColumns, limit, offset);
}

/*!
  This is an overloaded function. The list is sorted by the column name
  \a sortColumn in the \a order.
*/
template <class T, class S>
inline QList<T> tfGetModelListByCriteria(const TCriteria &cri, QString sortColumn, Tf::SortOrder order, int limit = 0, int offset = 0)
{
    QList<QPair<QString, Tf::SortOrder>> sortColumns = {qMakePair(sortColumn, order)};
    return tfGetModelListByCriteria<T, S>(cri, sortColumns, limit, offset);
}

/*!
  This is an overloaded function. The list isn't sorted. If \a cri is empty,
  all models are returned.
*/
template <class T, class S>
inline QList<T> tfGetModelListByCriteria(const TCriteria &cri = TCriteria(), int limit = 0, int offset = 0)
{
    QList<QPair<int, Tf::SortOrder>> sortColumns = {qMakePair(-1, Tf::AscendingOrder)};
    return tfGetModelListByCriteria<T, S>(cri, sortColumns, limit, offset);
}


/*!
  Returns the list of the models that meet the criteria \a cri in the MongoDB.
  \a T is the class of the model and \a S is the class of the MongoDB object,
  i.e. a subclass of TMongoObject. The list is sorted by the property index
  \a sortColumn in the \a order, or isn't sorted if \a sortColumn is negative.
  If \a limit is greater than 0, the number of models is limited to it, and the
  first \a offset documents are skipped.
  \sa TCriteria, TMongoODMapper
*/
template <class T, class S>
inline QList<T> tfGetModelListByMongoCriteria(const TCriteria &cri, int sortColumn, Tf::SortOrder order, int limit = 0, int offset = 0)
{
    TMongoODMapper<S> mapper;

    if (sortColumn >= 0) {
        mapper.setSortOrder(sortColumn, order);
    }
    if (limit > 0) {
        mapper.setLimit(limit);
    }
    if (offset > 0) {
        mapper.setOffset(offset);
    }
    QList<T> list;
    if (mapper.find(cri)) {
        while (mapper.next()) {
            list << T(mapper.value());
        }
    }
    return list;
}


/*!
  This is an overloaded function. The list isn't sorted.
*/
template <class T, class S>
inline QList<T> tfGetModelListByMongoCriteria(const TCriteria &cri, int limit = 0, int offset = 0)
{
    return tfGetModelListByMongoCriteria<T, S>(cri, -1, Tf::AscendingOrder, limit, offset);
}


/*!
  Converts the \a list of models to a JSON array. If \a properties is specified,
  only these properties are contained. The names are the ones of the model in
  lowerCamelCase.

  \code
  renderJson(tfConvertToJsonArray(Blog::getAll(), {"id", "title"}));
  \endcode
  \sa TAbstractModel::toJsonObject(), TActionController::renderJson()
*/
template <class T>
inline QJsonArray tfConvertToJsonArray(const QList<T> &list, const QStringList &properties = QStringList())
{
    QJsonArray array;
    for (auto &it : list) {
        array.append(it.toJsonObject(properties));
    }
    return array;
}


/*!
  Converts the \a list of models to a CBOR array.
  \sa TAbstractModel::toCborMap(), TActionController::renderCbor()
*/
template <class T>
inline QCborArray tfConvertToCborArray(const QList<T> &list)
{
    QCborArray array;
    for (auto &it : list) {
        array.append(QCborValue(it.toCborMap()));
    }
    return array;
}

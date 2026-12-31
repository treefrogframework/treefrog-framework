/* Copyright (c) 2012-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TActionContext>
#include <TBson>
#include <TMongoCursor>
#include <TMongoDriver>
#include <TMongoQuery>
#include <TSystemGlobal>

const QString ObjectIdKey("_id");

/*!
  \class TMongoQuery
  \brief The TMongoQuery class provides a means of operating a collection of
  MongoDB with QVariantMap.

  To use this class, set the option MongoDbSettingsFile in config/application.ini
  and edit config/mongodb.ini. The criteria and the documents are specified by a
  QVariantMap that represents a JSON object of MongoDB.

  \code
  TMongoQuery mongo("blog");

  QVariantMap doc = {{"title", "Hello"}, {"point", 10}};
  mongo.insert(doc);                       // "_id" is set to doc

  // { point: { $gte: 5 } } sorted by point in descending order
  QVariantMap cri = {{"point", QVariantMap {{"$gte", 5}}}};
  mongo.setLimit(20);
  if (mongo.find(cri, QVariantMap {{"point", -1}})) {
      while (mongo.next()) {
          QVariantMap doc = mongo.value();
      }
  }
  \endcode

  The cursor is shared by the queries in the same context; read all results of a
  find() before executing another find().

  If the criteria has a value of a type that can't be converted to BSON, such as
  QDate and QList<int>, the functions fail without executing the query. Use
  QDateTime and QVariantList instead.
  \sa TMongoODMapper, TMongoObject
*/

/*!
  Constructs a query for the \a collection, using the connection of the current
  context.
*/
TMongoQuery::TMongoQuery(const QString &collection) :
    _database(Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::MongoDB)),
    _collection(collection.trimmed())
{
}


/*!
  Constructs a query for the \a engine. Internal use only.
*/
TMongoQuery::TMongoQuery(Tf::KvsEngine engine, const QString &collection) :
    _database(Tf::currentDatabaseContext()->getKvsDatabase(engine)),
    _collection(collection.trimmed())
{
}

/*!
  Finds the documents that meet the \a criteria. The documents are sorted by the
  \a orderBy, whose keys are the names of the fields and values are 1 (ascending) or
  -1 (descending). If \a fields is specified, only these fields are retrieved.
  Returns true if successful; otherwise returns false. Read the documents by next()
  and value().
  \sa setLimit(), setOffset()
*/
bool TMongoQuery::find(const QVariantMap &criteria, const QVariantMap &orderBy, const QStringList &fields)
{
    if (!_database || !_database->isValid()) {
        tSystemError("TMongoQuery::find : driver not loaded");
        return false;
    }
    return driver()->find(_collection, criteria, orderBy, fields, _queryLimit, _queryOffset);
}

/*!
  Advances to the next document of the result. Returns true if there is one;
  otherwise returns false. Call this before reading the first document.
*/
bool TMongoQuery::next()
{
    if (!_database || !_database->isValid()) {
        return false;
    }
    return driver()->cursor().next();
}

/*!
  Returns the current document.
*/
QVariantMap TMongoQuery::value() const
{
    if (!_database || !_database->isValid()) {
        return QVariantMap();
    }
    return driver()->cursor().value();
}

/*!
  Returns the first document that meets the \a criteria. If \a fields is specified,
  only these fields are retrieved. If there is no such document, an empty map is
  returned.
*/
QVariantMap TMongoQuery::findOne(const QVariantMap &criteria, const QStringList &fields)
{
    if (!_database || !_database->isValid()) {
        tSystemError("TMongoQuery::findOne : driver not loaded");
        return QVariantMap();
    }
    return driver()->findOne(_collection, criteria, fields);
}


/*!
  Returns the document whose ObjectID is \a id. If \a fields is specified, only these
  fields are retrieved. If there is no such document, an empty map is returned.
*/
QVariantMap TMongoQuery::findById(const QString &id, const QStringList &fields)
{
    QVariantMap criteria;

    if (id.isEmpty()) {
        tSystemError("TMongoQuery::findById : ObjectId not found");
        return QVariantMap();
    }

    criteria[ObjectIdKey] = id;
    return findOne(criteria, fields);
}

/*!
  Inserts the \a document into the collection. If it has no "_id", an ObjectID is
  generated and set to the \a document. Returns true if successful; otherwise returns
  false.
*/
bool TMongoQuery::insert(QVariantMap &document)
{
    if (!_database || !_database->isValid()) {
        tSystemError("TMongoQuery::insert : driver not loaded");
        return false;
    }

    if (!document.contains(ObjectIdKey)) {
        // Sets Object ID
        document.insert(ObjectIdKey, TBson::generateObjectId());
    }

    int insertedCount = -1;
    QVariantMap reply;
    bool ret = driver()->insertOne(_collection, document, &reply);
    if (ret) {
        insertedCount = reply.value(QStringLiteral("insertedCount")).toInt();
    }
    tSystemDebug("TMongoQuery::insert insertedCount:{}", insertedCount);
    return (insertedCount == 1);
}

/*!
  Removes all documents that meet the \a criteria. Returns the number of the removed
  documents, or -1 if an error occurs.
  \warning If \a criteria is empty, all documents are removed.
*/
int TMongoQuery::remove(const QVariantMap &criteria)
{
    int deletedCount = -1;

    if (!_database || !_database->isValid()) {
        tSystemError("TMongoQuery::remove : driver not loaded");
        return deletedCount;
    }

    QVariantMap reply;
    bool res = driver()->removeMany(_collection, criteria, &reply);
    if (res) {
        deletedCount = reply.value(QStringLiteral("deletedCount")).toInt();
    }
    tSystemDebug("TMongoQuery::remove deletedCount:{}", deletedCount);
    return deletedCount;
}

/*!
  Removes the document whose ObjectID is equal to the "_id" of the \a document.
  Returns true if it was removed; otherwise returns false.
*/
bool TMongoQuery::removeById(const QVariantMap &document)
{
    QString id = document[ObjectIdKey].toString();
    if (id.isEmpty()) {
        tSystemError("TMongoQuery::removeById : ObjectId not found");
        return false;
    }

    QVariantMap criteria;
    criteria[ObjectIdKey] = id;
    return (remove(criteria) == 1);
}

/*!
  Updates one document that meets the \a criteria with the \a document. Only the
  fields of the \a document are updated by the operator $set, and the others remain.
  If \a upsert is true and there is no such document, a new one is inserted.

  Returns the number of the modified documents, or -1 if an error occurs. It is 0 if
  the values are the same as the current ones or a document was inserted.
*/
int TMongoQuery::update(const QVariantMap &criteria, const QVariantMap &document, bool upsert)
{
    int modifiedCount = -1;
    QVariantMap doc;
    QVariantMap tmp = document;

    if (!_database || !_database->isValid()) {
        tSystemError("TMongoQuery::update : driver not loaded");
        return modifiedCount;
    }

    tmp.remove(ObjectIdKey);
    if (!document.contains(QStringLiteral("$set"))) {
        doc.insert("$set", tmp);
    } else {
        doc = tmp;
    }

    QVariantMap reply;
    bool res = driver()->updateOne(_collection, criteria, doc, upsert, &reply);
    if (res) {
        modifiedCount = reply.value(QStringLiteral("modifiedCount")).toInt();
    }
    tSystemDebug("TMongoQuery::update modifiedCount:{}", modifiedCount);
    return modifiedCount;
}

/*!
  Updates all documents that meet the \a criteria with the \a document. Only the
  fields of the \a document are updated by the operator $set. Returns the number of
  the modified documents, or -1 if an error occurs.
*/
int TMongoQuery::updateMany(const QVariantMap &criteria, const QVariantMap &document)
{
    int modifiedCount = -1;
    QVariantMap doc;

    if (!_database || !_database->isValid()) {
        tSystemError("TMongoQuery::updateMany : driver not loaded");
        return modifiedCount;
    }

    if (!document.contains(QStringLiteral("$set"))) {
        doc.insert("$set", document);
    } else {
        doc = document;
    }

    QVariantMap reply;
    bool res = driver()->updateMany(_collection, criteria, doc, false, &reply);
    if (res) {
        modifiedCount = reply.value(QStringLiteral("modifiedCount")).toInt();
    }
    tSystemDebug("TMongoQuery::updateMany modifiedCount:{}", modifiedCount);
    return modifiedCount;
}

/*!
  Updates the document whose ObjectID is equal to the "_id" of the \a document.
  Returns true if it was modified; otherwise returns false.
*/
bool TMongoQuery::updateById(const QVariantMap &document)
{
    QString id = document[ObjectIdKey].toString();
    if (id.isEmpty()) {
        tSystemError("TMongoQuery::updateById : ObjectId not found");
        return false;
    }

    QVariantMap criteria;
    criteria[ObjectIdKey] = id;
    int modifiedCount = update(criteria, document, false);
    return (modifiedCount == 1);
}


/*!
  Returns the number of the documents that meet the \a criteria, or -1 if an error
  occurs.
*/
int TMongoQuery::count(const QVariantMap &criteria)
{
    if (!_database || !_database->isValid()) {
        tSystemError("TMongoQuery::count : driver not loaded");
        return -1;
    }
    return driver()->count(_collection, criteria);
}

/*!
  Returns the number of documents affected by the result's Mongo statement,
  or -1 if it cannot be determined.
*/
/*
int TMongoQuery::numDocsAffected() const
{
    int num = 0;
    QVariantMap status = driver()->getLastCommandStatus();
    num += status.value(QLatin1String("nInserted"), 0).toInt();
    // num += status.value(QLatin1String("nMatched"), 0).toInt();
    num += status.value(QLatin1String("nUpserted"), 0).toInt();
    num += status.value(QLatin1String("nRemoved"), 0).toInt();
    return num;
}
*/

/*!
  Returns the string of the last error.
*/
QString TMongoQuery::lastErrorString() const
{
    return driver()->lastErrorString();
}


/*!
  Returns the MongoDB driver associated with the TMongoQuery object.
*/
TMongoDriver *TMongoQuery::driver()
{
#ifdef TF_NO_DEBUG
    return (_database) ? (TMongoDriver *)_database->driver() : nullptr;
#else
    if (!_database || !_database->driver()) {
        return nullptr;
    }

    TMongoDriver *driver = dynamic_cast<TMongoDriver *>(_database->driver());
    if (!driver) {
        throw RuntimeException("cast error", __FILE__, __LINE__);
    }
    return driver;
#endif
}

/*!
  Returns the MongoDB driver associated with the TMongoQuery object.
*/
const TMongoDriver *TMongoQuery::driver() const
{
#ifdef TF_NO_DEBUG
    return (_database) ? (const TMongoDriver *)_database->driver() : nullptr;
#else
    if (!_database || !_database->driver()) {
        return nullptr;
    }

    const TMongoDriver *driver = dynamic_cast<const TMongoDriver *>(_database->driver());
    if (!driver) {
        throw RuntimeException("cast error", __FILE__, __LINE__);
    }
    return driver;
#endif
}


/*!
  \fn void TMongoQuery::setLimit(int limit)
  Sets the maximum number of documents retrieved by find() to \a limit. If it is 0,
  there is no limit.
*/

/*!
  \fn void TMongoQuery::setOffset(int offset)
  Sets the number of documents to be skipped by find() to \a offset.
*/



/*!
  \fn int TMongoQuery::limit() const
  Returns the maximum number of documents retrieved by find().
*/

/*!
  \fn int TMongoQuery::offset() const
  Returns the number of documents to be skipped by find().
*/

/*!
  \fn int TMongoQuery::updateMulti(const QVariantMap &criteria, const QVariantMap &document)
  Equivalent to updateMany().
*/

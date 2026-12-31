/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include "tsqldatabase.h"
#include "tsqldatabasepool.h"
#include "tsqldriverextension.h"
#include <TAppSettings>
#include <TSqlQuery>
#include <TWebApplication>
#include <QMap>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>

namespace {
QMap<QString, QString> queryCache;
QMutex cacheMutex;
}

/*!
  \class TSqlQuery
  \brief The TSqlQuery class executes SQL statements.

  This class inherits QSqlQuery. Use it for the queries that TSqlORMapper can't
  represent. The queries are executed in the transaction of the current context
  and written to the query log.

  \code
  TSqlQuery query;
  query.prepare("SELECT id, title FROM blog WHERE id > ? AND title LIKE ?");
  query.addBind(10).addBind("Qt%");
  if (query.exec()) {
      while (query.next()) {
          int id = query.value(0).toInt();
          QString title = query.value("title").toString();
      }
  }
  \endcode

  Bind the values given by users to the placeholders; don't concatenate them to
  the statement, to prevent SQL injection.
  \sa TSqlQueryORMapper, TSqlORMapper
*/


/*!
  Constructs a query for the database \a databaseId, i.e. the index in the option
  SqlDatabaseSettingsFiles in application.ini.
*/
TSqlQuery::TSqlQuery(int databaseId) :
    QSqlQuery(QString(), Tf::currentSqlDatabase(databaseId).sqlDatabase()), _databaseId(databaseId)
{
}


/*!
  Constructs a query for the database \a db.
*/
TSqlQuery::TSqlQuery(const QSqlDatabase &db) :
    QSqlQuery(db)
{
    _databaseId = TSqlDatabasePool::databaseIdFromName(db.connectionName());
}


/*!
  Loads a SQL statement from the file \a filename in the directory queryDirPath()
  and prepares it. The loaded statement is cached. Returns true if successful;
  otherwise returns false.
  \sa clearCachedQueries()
*/
bool TSqlQuery::load(const QString &filename)
{
    QMutexLocker locker(&cacheMutex);

    QString query = queryCache.value(filename);
    if (!query.isEmpty()) {
        return prepareQuery(query);
    }

    QDir dir(queryDirPath());
    QFile file(dir.filePath(filename));
    tSystemDebug("SQL_QUERY_ROOT: {}", dir.dirName());
    tSystemDebug("filename: {}", file.fileName());

    if (!file.open(QIODevice::ReadOnly)) {
        tSystemError("Unable to open file: {}", file.fileName());
        return false;
    }

    query = QObject::tr(file.readAll().constData());
    bool res = prepareQuery(query);
    if (res) {
        // Caches the query-string
        queryCache.insert(filename, query);
    }
    return res;
}

/*!
  Returns the path of the directory of SQL files, which is specified by the option
  SqlQueriesStoredDirectory in application.ini.
*/
QString TSqlQuery::queryDirPath() const
{
    const QString dir = Tf::app()->webRootPath() + Tf::appSettings()->value(Tf::SqlQueriesStoredDirectory).toString();
    return dir;
}

/*!
  Clears the SQL statements cached by load().
*/
void TSqlQuery::clearCachedQueries()
{
    QMutexLocker locker(&cacheMutex);
    queryCache.clear();
}

/*!
  Returns the \a identifier escaped according to the rules of the database
  \a databaseId. The \a type specifies whether it is a table name or a field name.
*/
QString TSqlQuery::escapeIdentifier(const QString &identifier, QSqlDriver::IdentifierType type, int databaseId)
{
    return escapeIdentifier(identifier, type, Tf::currentSqlDatabase(databaseId).sqlDatabase().driver());
}

/*!
  This is an overloaded function. The \a identifier is escaped according to the
  rules of the \a driver.
*/
QString TSqlQuery::escapeIdentifier(const QString &identifier, QSqlDriver::IdentifierType type, const QSqlDriver *driver)
{
    QString ret = identifier;
    if (driver && !driver->isIdentifierEscaped(identifier, type)) {
        ret = driver->escapeIdentifier(identifier, type);
    }
    return ret;
}

// Returns true if the type is a number, which the drivers write in a SQL statement as it is
static bool isNumericType(const QMetaType &type)
{
    switch (type.id()) {
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::ULong:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Char:
    case QMetaType::SChar:
    case QMetaType::UChar:
    case QMetaType::Double:
    case QMetaType::Float:
        return true;
    default:
        return false;
    }
}


// Returns true if the drivers quote or convert the value of the type
static bool isQuotedType(const QMetaType &type)
{
    switch (type.id()) {
    case QMetaType::QString:
    case QMetaType::QChar:
    case QMetaType::QDate:
    case QMetaType::QTime:
    case QMetaType::QDateTime:
    case QMetaType::QByteArray:
    case QMetaType::Bool:
        return true;
    default:
        return false;
    }
}


// Returns true if the string is a number in SQL, such as "-1", "0.5" and "1e+20"
static bool isNumericLiteral(const QString &str)
{
    static const QRegularExpression re(QStringLiteral("\\A[+-]?([0-9]+(\\.[0-9]*)?|\\.[0-9]+)([eE][+-]?[0-9]+)?\\z"));
    return re.match(str).hasMatch();
}


// Returns true if the type is a date or time and the value can't be converted to it
static bool isInvalidDateTime(const QVariant &val, const QMetaType &type)
{
    if (val.isNull()) {
        return false;
    }

    switch (type.id()) {
    case QMetaType::QDate:
        return !val.toDate().isValid();
    case QMetaType::QTime:
        return !val.toTime().isValid();
    case QMetaType::QDateTime:
        return !val.toDateTime().isValid();
    default:
        return false;
    }
}


static bool isEnumeration(const QMetaType &type)
{
    return type.flags() & QMetaType::IsEnumeration;
}


/*!
  Returns true if the value \a val can be written as the \a type in a SQL
  statement, i.e. returns false if the \a type is a number, a date or a time and the
  \a val is a value such as the string "abc". NULL can be written as any type.
*/
bool TSqlQuery::isFormattable(const QVariant &val, const QMetaType &type)
{
    if (isInvalidDateTime(val, type)) {
        return false;
    }

    const QMetaType valType = val.metaType();
    return !isNumericType(type) || val.isNull() || isNumericType(valType) || valType.id() == QMetaType::Bool
        || isEnumeration(valType) || isNumericLiteral(val.toString().trimmed());
}

/*!
  Returns the string of the value \a val as the \a type for a SQL statement of the
  database \a databaseId. Strings are quoted and escaped.

  If the \a type is a number, a string such as "123" is written without quotes. A
  value that isn't a number is quoted, not to be interpreted as a part of the SQL
  statement; how it's handled depends on the database. If the \a type is a date or
  a time and the value isn't, NULL is returned.
  \sa isFormattable()
*/
QString TSqlQuery::formatValue(const QVariant &val, const QMetaType &type, int databaseId)
{
    return formatValue(val, type, Tf::currentSqlDatabase(databaseId).sqlDatabase().driver());
}

/*!
  This is an overloaded function. The value is formatted by the \a driver.
*/
QString TSqlQuery::formatValue(const QVariant &val, const QMetaType &type, const QSqlDriver *driver)
{
    QMetaType metaType = type;
    if (!metaType.isValid()) {
        metaType = val.metaType();
    }

    if (isInvalidDateTime(val, metaType)) {
        return QStringLiteral("NULL");  // The driver of MySQL returns an empty string
    }

    // The drivers write a value as it is unless its type is known
    if (!isNumericType(metaType) && !isQuotedType(metaType) && !val.isNull()) {
        metaType = val.metaType();
        if (isEnumeration(metaType)) {
            return QString::number(val.toLongLong());
        }
        if (!isNumericType(metaType) && !isQuotedType(metaType) && metaType.id() != QMetaType::QUuid) {
            return formatValue(val.toString(), QMetaType(QMetaType::QString), driver);
        }
    }

    if (isNumericType(metaType) && !val.isNull() && !isNumericType(val.metaType()) && val.typeId() != QMetaType::Bool) {
        if (isEnumeration(val.metaType())) {
            return QString::number(val.toLongLong());
        }
        const QString str = val.toString().trimmed();
        return isNumericLiteral(str) ? str : formatValue(val.toString(), QMetaType(QMetaType::QString), driver);
    }

    QSqlField field(QStringLiteral("dummy"), metaType);
    if (type.id() == QMetaType::Char || type.id() == QMetaType::UChar) {
        field.setValue(val.toInt());  // forced cast to int
    } else if (type.id() == QMetaType::QString) {
        QString str = val.toString();
        if (str.isNull()) {
            field.clear();  // sets it to NULL
        } else {
            field.setValue(val);
        }
    } else {
        field.setValue(val);
    }
    return driver->formatValue(field);
}

/*!
  This is an overloaded function. The value is formatted by the driver of the
  \a database.
*/
QString TSqlQuery::formatValue(const QVariant &val, const QMetaType &type, const QSqlDatabase &database)
{
    return formatValue(val, type, database.driver());
}

/*!
  This is an overloaded function. The type of the value \a val itself is used.
*/
QString TSqlQuery::formatValue(const QVariant &val, const QSqlDriver *driver)
{
    return formatValue(val, val.metaType(), driver);
}

/*!
  Prepares the SQL statement \a query for execution and returns a reference to
  this object. Use '?' for the placeholders. The placeholders of the colon-name
  style, such as ':id', are not supported for MySQL and PostgreSQL.
  \sa bind(), addBind(), exec()
*/
TSqlQuery &TSqlQuery::prepare(const QString &query)
{
    prepareQuery(query);
    return *this;
}

/*!
  Prepares the SQL statement \a query in the way that exec() executes it.
  Returns true if successful; otherwise returns false. Internal use only.
*/
bool TSqlQuery::prepareQuery(const QString &query)
{
    QElapsedTimer time;
    time.start();

    const auto &db = Tf::currentSqlDatabase(_databaseId);
    bool res = false;

    if (db.isPreparedStatementSupported()) {
        QString statement = db.driverExtension()->prepareStatement(query, _statementName);
        if (statement.isEmpty()) {
            res = true;  // Already prepared on this connection
        } else {
            res = QSqlQuery::exec(statement);
            Tf::writeQueryLog(executedQuery(), res, lastError(), time.elapsed());
            if (!res) {
                db.driverExtension()->discardStatement(query);
                _statementName.clear();
            }
        }
    } else {
        res = QSqlQuery::prepare(query);
        if (!res) {
            Tf::writeQueryLog(QLatin1String("(Query prepare) ") + query, res, lastError(), time.elapsed());
        }
    }
    return res;
}

/*!
  Executes the SQL statement \a query. Returns true if successful; otherwise
  returns false. See QSqlQuery::lastError() for the error.
*/
bool TSqlQuery::exec(const QString &query)
{
    QElapsedTimer time;
    time.start();
    bool ret = QSqlQuery::exec(query);
    Tf::writeQueryLog(query, ret, lastError(), time.elapsed());
    return ret;
}

/*!
  Executes the prepared SQL statement with the bound values. Returns true if
  successful; otherwise returns false.
  \sa prepare()
*/
bool TSqlQuery::exec()
{
    bool ret = false;
    QElapsedTimer time;
    time.start();
    const auto &db = Tf::currentSqlDatabase(_databaseId);

    if (db.isPreparedStatementSupported()) {
        QString statement = db.driverExtension()->executeStatement(_statementName, _boundValues);
        _boundValues.clear();
        if (!statement.isEmpty()) {
            ret = QSqlQuery::exec(statement);
            Tf::writeQueryLog(executedQuery(), ret, lastError(), time.elapsed());
        } else {
            Tf::error("Unable to execute prepared query.");
        }
    } else {
        ret = QSqlQuery::exec();
        QString msg = executedQuery();
        QVariantList values = boundValues();
        if (!values.isEmpty()) {
            msg += QLatin1String("  -- ");
            for (auto &val : values) {
                msg += QChar('`');
                msg += val.toString();
                msg += QLatin1String("`, ");
            }
            msg.chop(2);
        }
        Tf::writeQueryLog(msg, ret, lastError(), time.elapsed());
    }

    return ret;
}

/*!
  Binds the value \a val to the \a placeholder, such as ":id", and returns a
  reference to this object. This isn't supported for MySQL and PostgreSQL; use
  addBind() or bind(int, const QVariant &).
*/
TSqlQuery &TSqlQuery::bind(const QString &placeholder, const QVariant &val)
{
    const auto &db = Tf::currentSqlDatabase(_databaseId);

    if (db.isPreparedStatementSupported()) {
        Tf::error("Not supported colon-name placeholder of prepared statement for the database");
    } else {
        QSqlQuery::bindValue(placeholder, val);
    }
    return *this;
}

/*!
  Binds the value \a val to the placeholder at the position \a pos, which starts
  at 0, and returns a reference to this object.
*/
TSqlQuery &TSqlQuery::bind(int pos, const QVariant &val)
{
    const auto &db = Tf::currentSqlDatabase(_databaseId);

    if (pos < 0) {
        return *this;
    }

    if (db.isPreparedStatementSupported()) {
        int d = pos - _boundValues.count();
        if (d >= 0) {
            for (int i = 0; i < d; i++) {
                _boundValues.append(QVariant());
            }
            _boundValues.append(val);
        } else {
            _boundValues[pos] = val;
        }
    } else {
        QSqlQuery::bindValue(pos, val);
    }
    return *this;
}

/*!
  Binds the value \a val to the next placeholder and returns a reference to this
  object. The order of the calls determines which placeholder a value is bound to.
*/
TSqlQuery &TSqlQuery::addBind(const QVariant &val)
{
    const auto &db = Tf::currentSqlDatabase(_databaseId);

    if (db.isPreparedStatementSupported()) {
        _boundValues.append(val);
    } else {
        QSqlQuery::addBindValue(val);
    }
    return *this;
}


/*!
  Returns the value bound to the placeholder at the position \a pos.
*/
QVariant TSqlQuery::boundValue(int pos) const
{
    const auto &db = Tf::currentSqlDatabase(_databaseId);
    return (db.isPreparedStatementSupported()) ? _boundValues.value(pos) : QSqlQuery::boundValue(pos);
}


/*!
  Returns the list of the bound values.
*/
QVariantList TSqlQuery::boundValues() const
{
    const auto &db = Tf::currentSqlDatabase(_databaseId);
    if (db.isPreparedStatementSupported()) {
        return _boundValues;
    } else {
        return QSqlQuery::boundValues();
    }
}


/*!
  \fn QVariant TSqlQuery::getNextValue()
  Advances to the next record and returns the value of its first field, or an
  invalid QVariant if there is no record. This is for a query that returns one
  value.

  \code
  TSqlQuery query;
  query.exec("SELECT COUNT(*) FROM blog");
  int count = query.getNextValue().toInt();
  \endcode
*/

/*!
  Returns the number of rows affected by the result's SQL statement, or -1
  if it cannot be determined. Note that for SELECT statements, the value is
  undefined; use size() instead. If the query is not active, -1 is returned.
  \fn int TSqlQuery::numRowsAffected() const
 */

/*!
  \fn int TSqlQuery::size() const
  Returns the number of the rows of the result, or -1 if it can't be determined,
  e.g. the database doesn't support it, such as SQLite, or the query isn't a
  SELECT statement. For the number of the rows affected by a non-SELECT
  statement, use numRowsAffected().
*/

/*!
  \fn bool TSqlQuery::next()
  Advances to the next record of the result. Returns true if there is one;
  otherwise returns false. Call this before reading the first record.
*/

/*!
  \fn QVariant TSqlQuery::value(int index) const
  Returns the value of the field at the \a index in the current record.
*/

/*!
  \fn QVariant TSqlQuery::value(const QString &name) const
  Returns the value of the field \a name in the current record. If there is no
  such field, an invalid QVariant is returned.
*/

/*!
  \fn QString TSqlQuery::formatValue(const QVariant &val, const QSqlDatabase &database)
  This is an overloaded function. The type of the value \a val itself is used.
*/

/*!
  \fn bool TSqlQuery::loadPreparedQuery(const QString &filename)
  Equivalent to load().
*/

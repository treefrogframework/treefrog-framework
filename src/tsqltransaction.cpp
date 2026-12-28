/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsqldatabasepool.h"
#include <QSqlDriver>
#include <TSqlTransaction>
#include <TSystemGlobal>
#include <TWebApplication>

/*!
  \class TSqlTransaction
  \brief The TSqlTransaction class represents a transaction of a SQL database.
  Internal use only.

  In an action, a transaction begins automatically when the database is accessed
  first, and is committed after the action. To roll it back, call
  TActionController::rollbackTransaction().
*/


/*!
  Constructor.
*/
TSqlTransaction::TSqlTransaction()
{
}


/*!
  Destructor. Rolls back the transaction if it is active.
*/
TSqlTransaction::~TSqlTransaction()
{
    rollback();
}


/*!
  Begins a transaction. Returns true if successful, already begun, or the
  transaction is disabled or unsupported.
*/
bool TSqlTransaction::begin()
{
    if (!_database->isValid()) {
        tSystemError("Can not begin transaction. Invalid database: {}", _database->connectionName());
        return false;
    }

    if (!_enabled) {
        return true;
    }

    if (!_database->sqlDatabase().driver()->hasFeature(QSqlDriver::Transactions)) {
        return true;
    }

    if (_active) {
        tSystemDebug("Has begun transaction already. database:{}", _database->connectionName());
        return true;
    }

    QElapsedTimer time;
    time.start();

    _active = _database->sqlDatabase().transaction();
    _connectionName = _database->sqlDatabase().connectionName();
    int id = TSqlDatabasePool::getDatabaseId(_database->sqlDatabase());
    if (_active) {
        Tf::traceQueryLog(time.elapsed(), "[BEGIN] [databaseId:{}] {}", id, _connectionName);
    } else {
        Tf::traceQueryLog(time.elapsed(), "[BEGIN Failed] [databaseId:{}] {}", id, _connectionName);
    }
    return _active;
}


/*!
  Commits the transaction if it is active. Returns true if successful; otherwise
  returns false.
*/
bool TSqlTransaction::commit()
{
    bool res = true;

    if (!_enabled) {
        return res;
    }

    if (_active) {
        if (!_database->sqlDatabase().isValid()) {
            tSystemWarn("Database is invalid. [{}]  [{}:{}]", _connectionName, __FILE__, __LINE__);
        } else {
            QElapsedTimer time;
            time.start();

            res = _database->sqlDatabase().commit();
            int id = TSqlDatabasePool::getDatabaseId(_database->sqlDatabase());

            if (Q_LIKELY(res)) {
                Tf::traceQueryLog(time.elapsed(), "[COMMIT] [databaseId:{}] {}", id, qUtf8Printable(_database->connectionName()));
            } else {
                Tf::traceQueryLog(time.elapsed(), "[COMMIT Failed] [databaseId:{}] {}", id, qUtf8Printable(_database->connectionName()));
            }
        }
    }

    _active = false;
    return res;
}


/*!
  Rolls back the transaction if it is active. Returns true if successful; otherwise
  returns false.
*/
bool TSqlTransaction::rollback()
{
    bool res = true;

    if (!_enabled) {
        return res;
    }

    if (_active) {
        if (!_database->isValid()) {
            tSystemWarn("Database is invalid. [{}]  [{}:{}]", _connectionName, __FILE__, __LINE__);
        } else {
            QElapsedTimer time;
            time.start();

            res = _database->sqlDatabase().rollback();
            int id = TSqlDatabasePool::getDatabaseId(_database->sqlDatabase());

            if (Q_LIKELY(res)) {
                Tf::traceQueryLog(time.elapsed(), "[ROLLBACK] [databaseId:{}] {}", id, qUtf8Printable(_database->connectionName()));
            } else {
                Tf::traceQueryLog(time.elapsed(), "[ROLLBACK Failed] [databaseId:{}] {}", id, qUtf8Printable(_database->connectionName()));
            }
        }
    }

    _active = false;
    return res;
}

/*!
  \fn TSqlDatabase::Handle &TSqlTransaction::database()
  Returns the handle of the database of this transaction.
*/

/*!
  \fn bool TSqlTransaction::isActive() const
  Returns true if the transaction has begun; otherwise returns false.
*/

/*!
  \fn void TSqlTransaction::setEnabled(bool enable)
  Enables the transaction if \a enable is true; otherwise disables it.
*/

/*!
  \fn void TSqlTransaction::setDisabled(bool disable)
  Disables the transaction if \a disable is true; otherwise enables it.
*/

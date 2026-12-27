/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tdatabasecontext.h"
#include "tkvsdatabasepool.h"
#include "tsqldatabasepool.h"
#include "tsystemglobal.h"
#include <TKvsDriver>
#include <TCache>
#include <TSystemGlobal>
#include <TWebApplication>
#include <QSqlDatabase>
#include <QtCore>
#include <ctime>
#include <thread>

namespace {
// Stores a pointer to current database context into TLS
thread_local TDatabaseContext *databaseContextPtrTls = nullptr;

}

/*!
  \class TDatabaseContext
  \brief The TDatabaseContext class holds the connections and the transactions of
  the databases in a context, such as a request.

  Usually applications don't use this class directly; the current one is returned
  by Tf::currentDatabaseContext(). A connection is taken from the pool when it is
  accessed first, and is returned to the pool when the context ends.
  \sa Tf::currentDatabaseContext()
*/

/*!
  Constructor.
*/
TDatabaseContext::TDatabaseContext()
{
    const int count = Tf::app()->sqlDatabaseSettingsCount();

    if (_sqlTransactions.size() < (size_t)count) {
        _sqlTransactions.resize(count);
    }

    if (_kvsDatabases.size() < (size_t)Tf::KvsEngine::Num) {
        _kvsDatabases.resize((size_t)Tf::KvsEngine::Num);
    }
}


/*!
  Destructor. Rolls back the active transactions and releases the connections.
*/
TDatabaseContext::~TDatabaseContext()
{
    release();
    delete _cachep;
}


/*!
  Returns the SQL database of the \a id and begins a transaction if it hasn't begun.
  If the \a id is invalid, RuntimeException is thrown.
*/
TSqlDatabase &TDatabaseContext::getSqlDatabase(int id)
{
    if (id < 0) {
        throw RuntimeException("error database id", __FILE__, __LINE__);
    }

    if (id >= Tf::app()->sqlDatabaseSettingsCount()) {
        throw RuntimeException("error database id", __FILE__, __LINE__);
    }

    TSqlTransaction &tx = _sqlTransactions[id];
    TSqlDatabase::Handle &handle = tx.database();

    if (handle && handle->isValid()) {
        return *handle;
    }

    int n = 0;
    do {
        if (!handle || !handle->isValid()) {
            handle = TSqlDatabasePool::instance()->database(id);
        }

        if (tx.begin()) {
            break;
        }

        handle = TSqlDatabase::Handle{};
    } while (++n < 2);  // try two times

    _idleElapsed = (uint)std::time(nullptr);
    return *handle;
}


/*!
  Rolls back the active transactions and returns the connections of the SQL
  databases to the pool.
*/
void TDatabaseContext::releaseSqlDatabases()
{
    rollbackTransactions();

    for (auto &tx : _sqlTransactions) {
        if (tx.database()) {
            tx.database() = TSqlDatabase::Handle{};
        }
    }
}


/*!
  Returns the handle of the KVS database of the \a engine.
*/
TKvsDatabase::Handle &TDatabaseContext::getKvsDatabase(Tf::KvsEngine engine)
{
    auto &handle = _kvsDatabases[(int)engine];
    if (!handle || !handle->isValid()) {
        handle = TKvsDatabasePool::instance()->database(engine);
    }

    _idleElapsed = (uint)std::time(nullptr);
    return handle;
}


/*!
  Returns the connections of the KVS databases to the pool.
*/
void TDatabaseContext::releaseKvsDatabases()
{
    for (auto &handle : _kvsDatabases) {
        if (handle) {
            handle = TKvsDatabase::Handle{};
        }
    }
}


/*!
  Rolls back the active transactions and returns all connections to the pool.
*/
void TDatabaseContext::release()
{
    // Releases all SQL database sessions
    releaseSqlDatabases();

    // Releases all KVS database sessions
    releaseKvsDatabases();

    _idleElapsed = 0;
}


/*!
  Enables the transaction of the SQL database \a id if \a enable is true; otherwise
  disables it. This must be called before the database is accessed.
*/
void TDatabaseContext::setTransactionEnabled(bool enable, int id)
{
    if (id < 0 || id >= (int)_sqlTransactions.size()) {
        Tf::error("Invalid database ID: {}", id);
        return;
    }

    _sqlTransactions[id].setEnabled(enable);
}


/*!
  Commits the transactions of all SQL databases.
*/
void TDatabaseContext::commitTransactions()
{
    for (auto it = _sqlTransactions.begin(); it != _sqlTransactions.end(); ++it) {
        it->commit();
    }
}


/*!
  Commits the transaction of the SQL database \a id. Returns true if successful;
  otherwise returns false.
*/
bool TDatabaseContext::commitTransaction(int id)
{
    bool res = false;

    if (id < 0 || id >= (int)_sqlTransactions.size()) {
        Tf::error("Failed to commit transaction. Invalid database ID: {}", id);
        return res;
    }

    TSqlTransaction &tx = _sqlTransactions[id];
    res = tx.commit();
    return res;
}


/*!
  Rolls back the transactions of all SQL databases.
*/
void TDatabaseContext::rollbackTransactions()
{
    for (auto it = _sqlTransactions.begin(); it != _sqlTransactions.end(); ++it) {
        it->rollback();
    }
}


/*!
  Rolls back the transaction of the SQL database \a id. Returns true if successful;
  otherwise returns false.
*/
bool TDatabaseContext::rollbackTransaction(int id)
{
    bool res = false;

    if (id < 0 || id >= (int)_sqlTransactions.size()) {
        Tf::error("Failed to rollback transaction. Invalid database ID: {}", id);
        return res;
    }
    res = _sqlTransactions[id].rollback();
    return res;
}


/*!
  Returns the seconds since a database was accessed last, or -1 if no database has
  been accessed.
*/
int TDatabaseContext::idleTime() const
{
    return (_idleElapsed > 0) ? (uint)std::time(nullptr) - _idleElapsed : -1;
}


/*!
  Returns the context set to the current thread, or null if there is none. Use
  Tf::currentDatabaseContext() instead in applications.
*/
TDatabaseContext *TDatabaseContext::currentDatabaseContext()
{
    return databaseContextPtrTls;
}


/*!
  Sets the \a context to the current thread. Internal use only.
*/
void TDatabaseContext::setCurrentDatabaseContext(TDatabaseContext *context)
{
    if (context && databaseContextPtrTls) {
        tSystemWarn("Duplicate set : setCurrentDatabaseContext()");
    }
    databaseContextPtrTls = context;
}


/*!
  Returns the cache of this context.
  \sa Tf::cache()
*/
TCache *TDatabaseContext::cache()
{
    if (!_cachep) {
        _cachep = new TCache;
    }
    return _cachep;
}

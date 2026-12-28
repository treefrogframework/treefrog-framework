#pragma once
#include <TSqlDatabase>
#include <TSqlTransaction>
#include <TKvsDatabase>
#include <TGlobal>
#include "tsqldatabasepool.h"
#include <vector>

class QSqlDatabase;
class TCache;


class T_CORE_EXPORT TDatabaseContext {
public:
    TDatabaseContext();
    virtual ~TDatabaseContext();
    TDatabaseContext(TDatabaseContext &&) = default;
    TDatabaseContext &operator=(TDatabaseContext &&) = default;

    TSqlDatabase &getSqlDatabase(int id = 0);
    TKvsDatabase::Handle &getKvsDatabase(Tf::KvsEngine engine);

    void setTransactionEnabled(bool enable, int id = 0);
    void release();
    void commitTransactions();
    bool commitTransaction(int id = 0);
    void rollbackTransactions();
    bool rollbackTransaction(int id = 0);
    int idleTime() const;
    TCache *cache();
    static TDatabaseContext *currentDatabaseContext();
    static void setCurrentDatabaseContext(TDatabaseContext *context);

protected:
    void releaseKvsDatabases();
    void releaseSqlDatabases();

    std::vector<TSqlTransaction> _sqlTransactions;
    std::vector<TKvsDatabase::Handle> _kvsDatabases;

private:
    uint _idleElapsed {0};
    TCache *_cachep {nullptr};

    T_DISABLE_COPY(TDatabaseContext)
};


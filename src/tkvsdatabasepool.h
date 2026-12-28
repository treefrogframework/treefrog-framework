#pragma once
#include <TAtomic>
#include <TKvsDatabase>
#include <TLockStack>
#include <TGlobal>
#include <QBasicTimer>
#include <QStack>
#include <QObject>
#include <QString>
#include <QMutex>
#include <vector>
#include <deque>


class T_CORE_EXPORT TKvsDatabasePool : public QObject {
    Q_OBJECT
public:
    using KvsDbPtr = std::unique_ptr<TKvsDatabase>;

    ~TKvsDatabasePool();
    TKvsDatabase::Handle database(Tf::KvsEngine engine);
    static TKvsDatabasePool *instance();

protected:
    void init();
    bool setDatabaseSettings(TKvsDatabase &database, Tf::KvsEngine engine) const;
    void timerEvent(QTimerEvent *event);

    static QString driverName(Tf::KvsEngine engine);

private:
    TKvsDatabasePool();
    void pool(KvsDbPtr dbptr);

    //mutable QRecursiveMutex _mutex;
    TAtomic<uint> *_lastCachedTime {nullptr};
    int _maxConnects {0};
    QBasicTimer _timer;
    std::vector<TLockStack<KvsDbPtr>> _availableDatabases;
    std::vector<TLockStack<KvsDbPtr>> _cachedDatabases;

    T_DISABLE_COPY(TKvsDatabasePool)
    T_DISABLE_MOVE(TKvsDatabasePool)
    friend class TKvsDatabase;
};

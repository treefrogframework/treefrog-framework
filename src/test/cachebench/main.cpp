//
// Benchmarks of the cache stores
//  shm    : TSharedMemoryKvs
//  sqlite : TCacheSQLiteStore
//  lmdb   : LMDB (if built with TF_HAVE_LMDB)
//
// Result: nanoseconds per operation (for parallel ones,
//         wall-clock time / total operations of all processes)
//
#include <TfTest/TfTest>
#include "tsharedmemorykvs.h"
#include "tcachefactory.h"
#include "tcachestore.h"
#include <QElapsedTimer>
#include <random>
#include <memory>
#ifdef Q_OS_UNIX
#include <sys/wait.h>
#include <unistd.h>
#endif
#ifdef TF_HAVE_LMDB
#include <lmdb.h>
#endif

constexpr int TTL = 3600;  // seconds


class Store {
public:
    virtual ~Store() { }
    virtual bool set(const QByteArray &key, const QByteArray &value, int seconds) = 0;
    virtual QByteArray get(const QByteArray &key) = 0;
    virtual void clear() = 0;
};


class ShmStore : public Store {
public:
    bool set(const QByteArray &key, const QByteArray &value, int seconds) override { return kvs.set(key, value, seconds); }
    QByteArray get(const QByteArray &key) override { return kvs.get(key); }
    void clear() override { kvs.clear(); }

private:
    TSharedMemoryKvs kvs;
};


class SqliteStore : public Store {
public:
    SqliteStore() :
        cache(TCacheFactory::create("sqlite"))
    {
        cache->open();
    }
    ~SqliteStore() { TCacheFactory::destroy("sqlite", cache); }
    bool set(const QByteArray &key, const QByteArray &value, int seconds) override { return cache->set(key, value, seconds); }
    QByteArray get(const QByteArray &key) override { return cache->get(key); }
    void clear() override { cache->clear(); }

private:
    TCacheStore *cache {nullptr};
};


#ifdef TF_HAVE_LMDB
// LMDB has no expiration, so the value is stored with the expiration time
// in front of it, as the other stores do.
class LmdbStore : public Store {
public:
    static QString path() { return QDir::tempPath() + "/tfcachebench.lmdb"; }

    LmdbStore()
    {
        mdb_env_create(&env);
        mdb_env_set_mapsize(env, (size_t)1024 * 1024 * 1024);
        // No sync, as the SQLite store uses 'synchronous=OFF'
        int rc = mdb_env_open(env, qUtf8Printable(path()), MDB_NOSUBDIR | MDB_NOSYNC | MDB_NOMETASYNC, 0644);
        if (rc) {
            qFatal("mdb_env_open: %s", mdb_strerror(rc));
        }

        MDB_txn *txn;
        mdb_txn_begin(env, nullptr, 0, &txn);
        mdb_dbi_open(txn, nullptr, 0, &dbi);
        mdb_txn_commit(txn);
    }

    ~LmdbStore()
    {
        if (rtxn) {
            mdb_txn_abort(rtxn);
        }
        mdb_env_close(env);
    }

    bool set(const QByteArray &key, const QByteArray &value, int seconds) override
    {
        int64_t expires = QDateTime::currentMSecsSinceEpoch() + (int64_t)seconds * 1000;
        MDB_txn *txn;
        if (mdb_txn_begin(env, nullptr, 0, &txn)) {
            return false;
        }

        MDB_val k {(size_t)key.size(), (void *)key.data()};
        MDB_val v {sizeof(expires) + value.size(), nullptr};
        if (mdb_put(txn, dbi, &k, &v, MDB_RESERVE)) {
            mdb_txn_abort(txn);
            return false;
        }
        std::memcpy(v.mv_data, &expires, sizeof(expires));
        std::memcpy((char *)v.mv_data + sizeof(expires), value.data(), value.size());
        return !mdb_txn_commit(txn);
    }

    QByteArray get(const QByteArray &key) override
    {
        // Reuses the read transaction, as recommended by LMDB
        if (rtxn) {
            mdb_txn_renew(rtxn);
        } else {
            mdb_txn_begin(env, nullptr, MDB_RDONLY, &rtxn);
        }

        QByteArray ret;
        MDB_val k {(size_t)key.size(), (void *)key.data()};
        MDB_val v;
        if (!mdb_get(rtxn, dbi, &k, &v) && v.mv_size >= sizeof(int64_t)) {
            int64_t expires;
            std::memcpy(&expires, v.mv_data, sizeof(expires));
            if (expires > QDateTime::currentMSecsSinceEpoch()) {
                ret = QByteArray((const char *)v.mv_data + sizeof(expires), v.mv_size - sizeof(expires));
            }
        }
        mdb_txn_reset(rtxn);
        return ret;
    }

    void clear() override
    {
        MDB_txn *txn;
        mdb_txn_begin(env, nullptr, 0, &txn);
        mdb_drop(txn, dbi, 0);
        mdb_txn_commit(txn);
    }

private:
    MDB_env *env {nullptr};
    MDB_dbi dbi {0};
    MDB_txn *rtxn {nullptr};
};
#endif


static Store *createStore(const QByteArray &name)
{
    if (name == "shm") {
        return new ShmStore;
    }
    if (name == "sqlite") {
        return new SqliteStore;
    }
#ifdef TF_HAVE_LMDB
    if (name == "lmdb") {
        return new LmdbStore;
    }
#endif
    return nullptr;
}


static QList<QByteArray> storeNames(bool parallel)
{
    QList<QByteArray> names {"shm"};
    if (!parallel) {
        // The SQL connection opened in the parent process cannot be
        // used in forked processes
        names << "sqlite";
    }
#ifdef TF_HAVE_LMDB
    names << "lmdb";
#endif
    return names;
}


struct BenchData {
    QList<QByteArray> keys;
    QList<QByteArray> missKeys;
    QList<QByteArray> values;
    QList<int> order;  // random order of access
};


// Generates the data once for each pair of the number and the value size
static const BenchData &benchData(int num, int valueSize)
{
    static QMap<QPair<int, int>, BenchData> cache;
    auto it = cache.find({num, valueSize});
    if (it != cache.end()) {
        return *it;
    }

    std::mt19937 gen(num + valueSize);
    auto bytes = [&](int len) {
        QByteArray ret(len, Qt::Uninitialized);
        for (int i = 0; i < len; i++) {
            ret[i] = (char)('a' + gen() % 26);
        }
        return ret;
    };

    BenchData d;
    for (int i = 0; i < num; i++) {
        d.keys << bytes(16);
        d.missKeys << bytes(17);  // different length from the keys
        d.values << bytes(valueSize);
        d.order << i;
    }
    std::shuffle(d.order.begin(), d.order.end(), gen);
    return *cache.insert({num, valueSize}, d);
}


static bool fill(Store *store, const BenchData &d)
{
    store->clear();
    for (int i = 0; i < d.keys.count(); i++) {
        if (!store->set(d.keys[i], d.values[i], TTL)) {
            return false;
        }
    }
    return true;
}


static void setResult(qint64 nsecs, int ops)
{
    QTest::setBenchmarkResult((qreal)nsecs / ops, QTest::WalltimeNanoseconds);
}


class CacheBench : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void init();

    void benchSet_data() { rows(); }
    void benchSet();
    void benchUpdate_data() { rows(); }
    void benchUpdate();
    void benchGetHit_data() { rows(); }
    void benchGetHit();
    void benchGetMiss_data() { rows(); }
    void benchGetMiss();
    void benchGetParallel_data() { parallelRows(); }
    void benchGetParallel();
    void benchMixedParallel_data() { parallelRows(); }
    void benchMixedParallel();

private:
    void rows();
    void parallelRows();
    void runParallel(int writePercent);
};


void CacheBench::initTestCase()
{
    TSharedMemoryKvs::initialize("tfcache.shm", "MEMORY_SIZE=512M");
    TCacheStore *cache = TCacheFactory::create("sqlite");
    cache->init();  // creates the table
    TCacheFactory::destroy("sqlite", cache);
#ifdef TF_HAVE_LMDB
    QFile::remove(LmdbStore::path());
    QFile::remove(LmdbStore::path() + "-lock");
#endif
}


void CacheBench::cleanupTestCase()
{
    QFile::remove("cachedb");  // DatabaseName of the SQLite store
    TSharedMemoryKvs().cleanup();
#ifdef TF_HAVE_LMDB
    QFile::remove(LmdbStore::path());
    QFile::remove(LmdbStore::path() + "-lock");
#endif
}


// Prints separators between the groups of the results
void CacheBench::init()
{
    static QByteArray lastFunction;
    static QByteArray lastStore;
    QByteArray function = QTest::currentTestFunction();
    QByteArray store = QByteArray(QTest::currentDataTag()).split('-').value(0);

    if (function != lastFunction) {
        std::printf("\n==================== %s ====================\n", function.data());
    } else if (store != lastStore) {
        std::printf("--------------------\n");
    }
    std::fflush(stdout);
    lastFunction = function;
    lastStore = store;
}


void CacheBench::rows()
{
    QTest::addColumn<QByteArray>("store");
    QTest::addColumn<int>("num");
    QTest::addColumn<int>("valueSize");

    for (auto &name : storeNames(false)) {
        for (int size : {100, 16 * 1024}) {
            QByteArray label = name + "-" + (size < 1024 ? QByteArray::number(size) + "B" : QByteArray::number(size / 1024) + "KB");
            QTest::newRow(label.data()) << name << 10000 << size;
        }
    }
}


void CacheBench::parallelRows()
{
    QTest::addColumn<QByteArray>("store");
    QTest::addColumn<int>("procs");

    for (auto &name : storeNames(true)) {
        for (int procs : {1, 2, 4, 8}) {
            QByteArray label = name + "-" + QByteArray::number(procs) + "proc";
            QTest::newRow(label.data()) << name << procs;
        }
    }
}


void CacheBench::benchSet()
{
    QFETCH(QByteArray, store);
    QFETCH(int, num);
    QFETCH(int, valueSize);
    const auto &d = benchData(num, valueSize);
    std::unique_ptr<Store> st(createStore(store));
    st->clear();

    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        if (!st->set(d.keys[i], d.values[i], TTL)) {
            QFAIL("set failed");
        }
    }
    setResult(timer.nsecsElapsed(), num);
}


void CacheBench::benchUpdate()
{
    QFETCH(QByteArray, store);
    QFETCH(int, num);
    QFETCH(int, valueSize);
    const auto &d = benchData(num, valueSize);
    std::unique_ptr<Store> st(createStore(store));
    QVERIFY(fill(st.get(), d));

    QElapsedTimer timer;
    timer.start();
    for (int i : d.order) {
        if (!st->set(d.keys[i], d.values[(i + 1) % num], TTL)) {
            QFAIL("set failed");
        }
    }
    setResult(timer.nsecsElapsed(), num);
}


void CacheBench::benchGetHit()
{
    QFETCH(QByteArray, store);
    QFETCH(int, num);
    QFETCH(int, valueSize);
    const auto &d = benchData(num, valueSize);
    std::unique_ptr<Store> st(createStore(store));
    QVERIFY(fill(st.get(), d));

    QElapsedTimer timer;
    timer.start();
    for (int i : d.order) {
        if (st->get(d.keys[i]).size() != valueSize) {
            QFAIL("get failed");
        }
    }
    setResult(timer.nsecsElapsed(), num);
}


void CacheBench::benchGetMiss()
{
    QFETCH(QByteArray, store);
    QFETCH(int, num);
    QFETCH(int, valueSize);
    const auto &d = benchData(num, valueSize);
    std::unique_ptr<Store> st(createStore(store));
    QVERIFY(fill(st.get(), d));

    QElapsedTimer timer;
    timer.start();
    for (int i : d.order) {
        if (!st->get(d.missKeys[i]).isEmpty()) {
            QFAIL("get failed");
        }
    }
    setResult(timer.nsecsElapsed(), num);
}


void CacheBench::benchGetParallel()
{
    runParallel(0);
}


void CacheBench::benchMixedParallel()
{
    runParallel(10);  // 90% get, 10% set
}


void CacheBench::runParallel(int writePercent)
{
#ifndef Q_OS_UNIX
    Q_UNUSED(writePercent);
    QSKIP("fork() not supported");
#else
    QFETCH(QByteArray, store);
    QFETCH(int, procs);
    constexpr int NUM = 10000;
    constexpr int OPS = 100000;  // per process
    const auto &d = benchData(NUM, 100);

    {
        // Closed before fork, since LMDB must not be used across fork
        std::unique_ptr<Store> st(createStore(store));
        QVERIFY(fill(st.get(), d));
    }

    int pipefd[2];
    QCOMPARE(pipe(pipefd), 0);

    QList<pid_t> pids;
    for (int p = 0; p < procs; p++) {
        pid_t pid = fork();
        if (pid == 0) {
            ::close(pipefd[1]);
            std::unique_ptr<Store> st(createStore(store));
            char c;
            if (::read(pipefd[0], &c, 1) < 0) {  // waits for start
                _exit(2);
            }
            for (int i = 0; i < OPS; i++) {
                int idx = d.order[(i + p * 997) % NUM];
                if (writePercent > 0 && i % 100 < writePercent) {
                    if (!st->set(d.keys[idx], d.values[idx], TTL)) {
                        _exit(1);
                    }
                } else if (st->get(d.keys[idx]).size() != 100) {
                    _exit(1);
                }
            }
            st.reset();
            _exit(0);
        }
        QVERIFY(pid > 0);
        pids << pid;
    }

    ::close(pipefd[0]);
    Tf::msleep(100);  // waits for the children to open the store
    QElapsedTimer timer;
    timer.start();
    ::close(pipefd[1]);  // starts all

    bool ok = true;
    for (pid_t pid : pids) {
        int status = 0;
        waitpid(pid, &status, 0);
        ok &= (WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    setResult(timer.nsecsElapsed(), OPS * procs);
    QVERIFY(ok);
#endif
}


TF_TEST_SQL_MAIN(CacheBench, false)  // auto-commit for each query
#include "main.moc"

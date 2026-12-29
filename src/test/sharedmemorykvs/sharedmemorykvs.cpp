#include <TfTest/TfTest>
#include "tsharedmemorykvs.h"
#include "tsharedmemorykvsdriver.h"
#include "tsharedmemoryallocator.h"
#include "tsharedmemory.h"
#include "tglobal.h"
#include <QElapsedTimer>
#include <atomic>
#include <bit>
#include <memory>
#include <random>
#ifdef Q_OS_UNIX
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <poll.h>
#endif


static QMap<QByteArray, QByteArray> qmap;
const QByteArray ckey = QUuid::createUuid().toByteArray();

class TestSharedMemoryKvs : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
#ifdef Q_OS_UNIX
    void testInitializeConcurrently();
#endif
    void testAlloc1_data();
    void testAlloc1();
    void testAlloc2_data();
    void testAlloc2();
    void testAlloc3_data();
    void testAlloc3();
    void testAlloc4();
    void testInvalidArguments();
    void testRemoveNotExist();
    void testLargeValue();
    void testUpdateAfterRemove();
    void testRandomOperations();
    void testExpireAndGc();
    void testLongExpiry();
    void testSetAfterAllExpired();
    void testCompareWithQMap();
    void testCompareIterator();
    void testConcurrentReadWrite();
    void testGrowGradually();
    void testSlotFilter();
    void testReadWhileGrowing();
    void testGcWhileGrowing();
    void testGcDoesNotBlockOthers();
    void testGcIsPartial();
    void testGcRemovesAll();
    void testGcByProcesses();
    void testFormatVersion();

    // Benchmarks (ns per operation)
    void benchSet_data();
    void benchSet();
    void benchGetHit_data();
    void benchGetHit();
    void benchGetMiss_data();
    void benchGetMiss();
    void benchUpdate_data();
    void benchUpdate();
    void benchRemoveInsert_data();
    void benchRemoveInsert();
    void benchGetParallel_data();
    void benchGetParallel();
    void benchGetLargeValue_data();
    void benchGetLargeValue();
    void benchGc_data();
    void benchGc();
    void benchSetMaxLatency_data();
    void benchSetMaxLatency();
    void benchMixedParallel_data();
    void benchMixedParallel();

    // Run at the end since it fills up the memory (and may crash)
    void testGrowOutOfMemory();

    // Run at the end since a failure may break the lock
    void testLockHeldByDeadProcess();
    void testLockHeldByLiveProcess();
    void testClearedAfterWriterDied_data();
    void testClearedAfterWriterDied();
    void testRelockInIterator();

    // Run at the very end since it corrupts the hash table
    void testRecoverFromCorruption();
};


static QByteArray randomString(int length)
{
    constexpr auto ch = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+/^=_[]@:;!#$%()~? \t\n";
    QByteArray ret;
    int max = (int)strlen(ch) - 1;

    for (int i = 0; i < length; ++i) {
        ret += ch[Tf::random(max)];
    }
    return ret;
}


// Random bytes including '\0', reproducible by the generator
static QByteArray randomBytes(std::mt19937 &gen, int length)
{
    QByteArray ret(length, Qt::Uninitialized);
    for (int i = 0; i < length; ++i) {
        ret[i] = (char)(gen() & 0xFF);
    }
    return ret;
}


void TestSharedMemoryKvs::initTestCase()
{
    // Must not crash before the initialization, and must be available after it
    TSharedMemoryAllocator::unlink("tfcache.shm");
    for (int i = 0; i < 300; i++) {  // More than the pooled connections
        TSharedMemoryKvs kvs;
        QVERIFY(!kvs.set(ckey, "value", 10));
        QVERIFY(kvs.get(ckey).isEmpty());
        QVERIFY(!kvs.remove(ckey));
        QCOMPARE(kvs.count(), 0U);
        kvs.clear();
        kvs.gc();
    }

    QVERIFY(TSharedMemoryKvs::initialize("tfcache.shm", "MEMORY_SIZE=512M"));

    TSharedMemoryKvs smkvs;
    smkvs.clear();
    QCOMPARE(smkvs.count(), 0U);
    smkvs.set(ckey, "value", 10);
}


void TestSharedMemoryKvs::cleanupTestCase()
{
    TSharedMemoryKvs smkvs;
    smkvs.cleanup();
}

#ifdef Q_OS_UNIX
// Some processes create the shared memory of the same name while the others attach it
void TestSharedMemoryKvs::testInitializeConcurrently()
{
    const QString name = "tfinittest.shm";
    QList<pid_t> children;

    for (int i = 0; i < 8; i++) {
        pid_t pid = ::fork();
        QVERIFY(pid >= 0);
        if (!pid) {
            bool ok = true;
            int attached = 0;
            for (int n = 0; n < 2000 && ok; n++) {
                if (i < 4) {
                    ok = TSharedMemoryKvs::initialize(name, "MEMORY_SIZE=1M");
                } else if (auto *allocator = TSharedMemoryAllocator::attach(name); allocator) {
                    attached++;
                    ok = (allocator->lock() && allocator->unlock());
                    delete allocator;
                }
            }
            ::_exit(ok ? 0 : 1);
        }
        children << pid;
    }

    for (auto pid : children) {
        int status = -1;
        QCOMPARE(::waitpid(pid, &status, 0), pid);
        QCOMPARE(status, 0);
    }
    TSharedMemoryAllocator::unlink(name);
}
#endif


void TestSharedMemoryKvs::testAlloc1_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("1") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << randomString(64);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << randomString(128);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256);
}


void TestSharedMemoryKvs::testAlloc1()
{
    //
    // Insert & Get
    //
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TSharedMemoryKvs smkvs;
    QCOMPARE(smkvs.get(key).isEmpty(), true);  // empty
    smkvs.set(key, value, 10);
    auto val = smkvs.get(key);
    QCOMPARE(val, value);
}


void TestSharedMemoryKvs::testAlloc2_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("1") << ckey
                       << QByteArray("こんにちは");
    QTest::newRow("2") << ckey
                       << randomString(64);
    QTest::newRow("3") << ckey
                       << randomString(128);
    QTest::newRow("4") << ckey
                       << randomString(256);
}


void TestSharedMemoryKvs::testAlloc2()
{
    //
    // Insert by same key and get
    //
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TSharedMemoryKvs smkvs;
    uint num = smkvs.count();
    smkvs.set(key, value, 10);
    auto val = smkvs.get(key);
    QCOMPARE(val, value);
    QCOMPARE(smkvs.count(), num);
}


void TestSharedMemoryKvs::testAlloc3_data()
{
    int d = 100;
    TSharedMemoryKvs smkvs;

    while (smkvs.loadFactor() < 0.2) {
        if (!smkvs.set(QByteArray::number((uint)Tf::random(1000, 1000 + d++)), randomString(128), 10)) {
            break;
        }
    }

    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("1") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << randomString(64);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << randomString(128);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256);
}


void TestSharedMemoryKvs::testAlloc3()
{
    //
    // Insert and Remove
    //
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TSharedMemoryKvs smkvs;
    uint num = smkvs.count();
    QCOMPARE(smkvs.get(key).isEmpty(), true);  // empty
    QVERIFY(smkvs.set(key, value, 10));
    QCOMPARE(smkvs.count(), num + 1);
    QVERIFY(smkvs.remove(key));
    QCOMPARE(smkvs.get(key), QByteArray());
    QCOMPARE(smkvs.count(), num);
}


void TestSharedMemoryKvs::testAlloc4()
{
    //
    // Checks timeout
    //

    int d = 100;
    TSharedMemoryKvs smkvs;

    while (smkvs.loadFactor() < 0.2) {
        if (!smkvs.set(QByteArray::number((uint)Tf::random(1000, 1000 + d++)), randomString(128), 100)) {
            break;
        }
    }

    for (int i = 0; i < 3; i++) {
        auto key = QUuid::createUuid().toByteArray();
        int seconds = Tf::random(1, 2);

        QCOMPARE(smkvs.get(key), QByteArray());  // empty
        smkvs.set(key, "hoge", seconds);
        QVERIFY(!smkvs.get(key).isEmpty());  // not empty
        Tf::msleep(seconds * 1000 + 20);
        auto val = smkvs.get(key);
        QCOMPARE(val, QByteArray());  // timeout, empty
    }
}


void TestSharedMemoryKvs::testInvalidArguments()
{
    TSharedMemoryKvs smkvs;
    uint num = smkvs.count();

    QVERIFY(!smkvs.set(QByteArray(), "value", 10));  // empty key
    QVERIFY(!smkvs.set("key-zero-sec", "value", 0));  // invalid expiry
    QVERIFY(!smkvs.set("key-minus-sec", "value", -1));
    QCOMPARE(smkvs.get(QByteArray()), QByteArray());
    QCOMPARE(smkvs.get("key-zero-sec"), QByteArray());
    QVERIFY(!smkvs.remove(QByteArray()));
    QCOMPARE(smkvs.count(), num);
}


void TestSharedMemoryKvs::testRemoveNotExist()
{
    TSharedMemoryKvs smkvs;
    uint num = smkvs.count();
    auto key = QUuid::createUuid().toByteArray();

    QVERIFY(!smkvs.remove(key));
    QVERIFY(smkvs.set(key, "value", 10));
    QVERIFY(smkvs.remove(key));
    QVERIFY(!smkvs.remove(key));  // removed already
    QCOMPARE(smkvs.count(), num);
}


void TestSharedMemoryKvs::testLargeValue()
{
    std::mt19937 gen(1);
    TSharedMemoryKvs smkvs;
    uint num = smkvs.count();
    auto key = QUuid::createUuid().toByteArray();
    auto large = randomBytes(gen, 4 * 1024 * 1024);  // 4MB

    QVERIFY(smkvs.set(key, large, 10));
    QCOMPARE(smkvs.get(key), large);
    QVERIFY(smkvs.set(key, "small", 10));  // shrink
    QCOMPARE(smkvs.get(key), QByteArray("small"));
    QVERIFY(smkvs.set(key, large, 10));  // grow
    QCOMPARE(smkvs.get(key), large);
    QCOMPARE(smkvs.count(), num + 1);
    QVERIFY(smkvs.remove(key));
    QCOMPARE(smkvs.count(), num);
}


void TestSharedMemoryKvs::testUpdateAfterRemove()
{
    //
    // Updating keys after removing other keys must not create
    // duplicate entries; a removed (or stale) value must never come back.
    //
    constexpr int NUM = 20000;
    std::mt19937 gen(777);
    QList<QByteArray> keys;
    for (int i = 0; i < NUM; i++) {
        keys << randomBytes(gen, 20);
    }

    TSharedMemoryKvs smkvs;
    smkvs.clear();

    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.set(keys[i], "v1", 100));
    }
    for (int i = 0; i < NUM; i += 2) {
        QVERIFY(smkvs.remove(keys[i]));  // makes deleted slots
    }
    for (int i = 1; i < NUM; i += 2) {
        QVERIFY(smkvs.set(keys[i], "v2", 100));  // update
    }
    QCOMPARE(smkvs.count(), (uint)NUM / 2);

    for (int i = 1; i < NUM; i += 2) {
        QCOMPARE(smkvs.get(keys[i]), QByteArray("v2"));
        QVERIFY(smkvs.remove(keys[i]));
    }

    int stale = 0;
    for (int i = 0; i < NUM; i++) {
        stale += !smkvs.get(keys[i]).isEmpty();
    }
    QCOMPARE(stale, 0);
    QCOMPARE(smkvs.count(), 0U);
}


void TestSharedMemoryKvs::testRandomOperations()
{
    //
    // Random set/get/remove compared with QHash
    //
    constexpr int NUM_KEYS = 3000;
    constexpr int NUM_OPS = 300000;
    std::mt19937 gen(2026);
    QList<QByteArray> keys;
    QHash<QByteArray, QByteArray> model;

    for (int i = 0; i < NUM_KEYS; i++) {
        keys << randomBytes(gen, 1 + gen() % 40);
    }

    TSharedMemoryKvs smkvs;
    smkvs.clear();

    for (int i = 0; i < NUM_OPS; i++) {
        const QByteArray &key = keys[gen() % NUM_KEYS];
        uint op = gen() % 100;

        if (op < 45) {
            auto value = randomBytes(gen, 1 + gen() % 300);
            QVERIFY(smkvs.set(key, value, 1000));
            model.insert(key, value);
        } else if (op < 70) {
            QCOMPARE(smkvs.remove(key), model.remove(key));
        } else {
            QCOMPARE(smkvs.get(key), model.value(key));
        }

        if (i % 10000 == 0) {
            QCOMPARE(smkvs.count(), (uint)model.count());
        }
    }

    // Checks all keys
    for (const auto &key : keys) {
        QCOMPARE(smkvs.get(key), model.value(key));
    }
    QCOMPARE(smkvs.count(), (uint)model.count());

    // Checks by iterator
    int cnt = 0;
    for (auto it = smkvs.begin(); it != smkvs.end(); ++it) {
        QVERIFY(model.contains(it.key()));
        QCOMPARE(it.value(), model.value(it.key()));
        cnt++;
    }
    QCOMPARE(cnt, model.count());

    smkvs.clear();
    QCOMPARE(smkvs.count(), 0U);
}


// Calls gc() repeatedly until the number of the items is reduced to count
static bool gcUntil(TSharedMemoryKvs &kvs, uint count)
{
    for (int i = 0; i < 10000 && kvs.count() > count; i++) {
        kvs.gc();
    }
    return kvs.count() == count;
}


void TestSharedMemoryKvs::testExpireAndGc()
{
    constexpr int NUM = 1000;
    TSharedMemoryKvs smkvs;
    smkvs.clear();

    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.set("short" + QByteArray::number(i), "value", 1));
        QVERIFY(smkvs.set("long" + QByteArray::number(i), "value", 100));
    }
    QCOMPARE(smkvs.count(), (uint)NUM * 2);

    Tf::msleep(1100);

    for (int i = 0; i < NUM; i++) {
        QCOMPARE(smkvs.get("short" + QByteArray::number(i)), QByteArray());  // expired
        QCOMPARE(smkvs.get("long" + QByteArray::number(i)), QByteArray("value"));
    }

    QVERIFY(gcUntil(smkvs, NUM));

    for (int i = 0; i < NUM; i++) {
        QCOMPARE(smkvs.get("long" + QByteArray::number(i)), QByteArray("value"));
    }

    // Sets the expired keys again
    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.set("short" + QByteArray::number(i), "value2", 100));
    }
    QCOMPARE(smkvs.count(), (uint)NUM * 2);

    smkvs.clear();
    QCOMPARE(smkvs.count(), 0U);
}


void TestSharedMemoryKvs::testLongExpiry()
{
    //
    // Expiry longer than 24.8 days (INT_MAX msecs) must not overflow
    //
    TSharedMemoryKvs smkvs;
    uint num = smkvs.count();

    const QList<int> secondsList = {
        30 * 24 * 3600,  // 30 days
        365 * 24 * 3600,  // 1 year
        INT_MAX,
    };

    for (int seconds : secondsList) {
        auto key = QUuid::createUuid().toByteArray();
        QVERIFY(smkvs.set(key, "value", seconds));
        QVERIFY2(smkvs.get(key) == QByteArray("value"), qPrintable(QString("expired immediately: %1 secs").arg(seconds)));
        QVERIFY(smkvs.remove(key));
    }
    QCOMPARE(smkvs.count(), num);
}


void TestSharedMemoryKvs::testSetAfterAllExpired()
{
    //
    // When the memory is full of expired items, a new item must be
    // stored by reclaiming the memory of the expired items.
    //
    TSharedMemoryKvs smkvs;
    smkvs.clear();

    // Fills up the memory with items expiring in 1 second
    const QByteArray value(64 * 1024, 'x');
    int num = 0;
    while (smkvs.set(QByteArray("exp") + QByteArray::number(num), value, 1)) {
        num++;
    }
    QVERIFY(num > 0);

    Tf::msleep(1100);  // all items expire

    // A larger value than the expired ones
    const QByteArray large(4 * 1024 * 1024, 'y');
    bool ok = smkvs.set("new", large, 100);
    smkvs.clear();
    QVERIFY2(ok, "memory of expired items not reclaimed");
}


static void insert(uint count, float factor)
{
    QByteArray key, value;
    TSharedMemoryKvs smkvs;

    while (smkvs.count() < count || smkvs.loadFactor() < factor) {
        key = randomString(Tf::random(10, 20));
        value = randomString(Tf::random(16, 128));

        qmap.insert(key, value);  // QMap

        bool ok = smkvs.set(key, value, 1200);  // TSharedMemoryKvs
        QVERIFY(ok);
        if (!ok) {
            break;
        }
    }
}


void TestSharedMemoryKvs::testCompareWithQMap()
{
    // insert data
    insert(40000, 0.65);  // below the rehash threshold 0.7

    TSharedMemoryKvs smkvs;

    // check values
    for (auto it = qmap.constBegin(); it != qmap.constEnd(); ++it) {
        auto res = smkvs.get(it.key());
        QCOMPARE(res, it.value());
    }

    QCOMPARE(smkvs.count(), (uint)qmap.count());

    // remove values
    for (QMutableMapIterator<QByteArray, QByteArray> it(qmap); it.hasNext();) {
        it.next();
        smkvs.remove(it.key()); // remove
        it.remove();

        if (smkvs.count() < 10000) {
            break;
        }
    }

    // check values
    for (auto it = qmap.constBegin(); it != qmap.constEnd(); ++it) {
        auto res = smkvs.get(it.key());
        QCOMPARE(res, it.value());
    }

    QCOMPARE(smkvs.count(), (uint)qmap.count());

    // insert data
    insert(40000, 0.65);  // below the rehash threshold 0.7

    // check values
    for (auto it = qmap.constBegin(); it != qmap.constEnd(); ++it) {
        auto res = smkvs.get(it.key());
        QCOMPARE(res, it.value());
    }

    QCOMPARE(smkvs.count(), (uint)qmap.count());

    smkvs.clear();
    qmap.clear();
    QCOMPARE(smkvs.count(), 0U);
}


void TestSharedMemoryKvs::testCompareIterator()
{
    // insert data
    insert(40000, 0.65);  // below the rehash threshold 0.7

    TSharedMemoryKvs smkvs;

    int cnt = 0;
    for (auto it = smkvs.begin(); it != smkvs.end(); ++it) {
        auto val = qmap.value(it.key());
        QCOMPARE(it.value(), val);
        cnt++;
    }
    QCOMPARE(cnt, qmap.count());

    for (auto it = qmap.begin(); it != qmap.end(); ++it) {
        auto val = smkvs.get(it.key());
        QCOMPARE(it.value(), val);
    }

    // remove-check
    cnt = 0;
    for (auto it = smkvs.begin(); it != smkvs.end(); ++it) {
        auto val = qmap.value(it.key());
        if (val == it.value()) {
            it.remove();
            cnt++;
        }
    }
    QCOMPARE(cnt, qmap.count());
    QCOMPARE(smkvs.count(), 0U);
    qmap.clear();
}


//
// Benchmarks
//  Test data is generated in advance so that only the KVS operations
//  are measured. Results are reported in nanoseconds per operation.
//

struct BenchData {
    QList<QByteArray> keys;
    QList<QByteArray> values;
    QList<QByteArray> missKeys;  // keys not stored
};


static const BenchData &benchData(int num)
{
    static QMap<int, BenchData> cache;

    if (!cache.contains(num)) {
        std::mt19937 gen(num);
        BenchData &d = cache[num];
        for (int i = 0; i < num; i++) {
            d.keys << randomBytes(gen, 16 + gen() % 16);
            d.values << randomBytes(gen, 64 + gen() % 192);
            d.missKeys << randomBytes(gen, 16 + gen() % 16);
        }
    }
    return cache[num];
}


static void benchRows()
{
    QTest::addColumn<int>("num");
    QTest::newRow("1k") << 1000;
    QTest::newRow("10k") << 10000;
    QTest::newRow("100k") << 100000;
    QTest::newRow("300k") << 300000;
}


static bool fillKvs(TSharedMemoryKvs &smkvs, const BenchData &d)
{
    smkvs.clear();
    for (int i = 0; i < d.keys.count(); i++) {
        if (!smkvs.set(d.keys[i], d.values[i], 3600)) {
            return false;
        }
    }
    return smkvs.count() == (uint)d.keys.count();
}


static void setResult(qint64 nsecs, int ops)
{
    QTest::setBenchmarkResult((qreal)nsecs / ops, QTest::WalltimeNanoseconds);
}


void TestSharedMemoryKvs::benchSet_data() { benchRows(); }
void TestSharedMemoryKvs::benchSet()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smkvs;
    smkvs.clear();

    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        smkvs.set(d.keys[i], d.values[i], 3600);
    }
    setResult(timer.nsecsElapsed(), num);

    QCOMPARE(smkvs.count(), (uint)num);
    for (int i = 0; i < num; i++) {
        QCOMPARE(smkvs.get(d.keys[i]), d.values[i]);
    }
    smkvs.clear();
}


void TestSharedMemoryKvs::benchGetHit_data() { benchRows(); }
void TestSharedMemoryKvs::benchGetHit()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smkvs;
    QVERIFY(fillKvs(smkvs, d));

    qint64 total = 0;
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        total += smkvs.get(d.keys[i]).size();
    }
    setResult(timer.nsecsElapsed(), num);

    qint64 expected = 0;
    for (const auto &v : d.values) {
        expected += v.size();
    }
    QCOMPARE(total, expected);
    smkvs.clear();
}


void TestSharedMemoryKvs::benchGetMiss_data() { benchRows(); }
void TestSharedMemoryKvs::benchGetMiss()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smkvs;
    QVERIFY(fillKvs(smkvs, d));

    qint64 total = 0;
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        total += smkvs.get(d.missKeys[i]).size();
    }
    setResult(timer.nsecsElapsed(), num);

    QCOMPARE(total, 0);
    smkvs.clear();
}


void TestSharedMemoryKvs::benchUpdate_data() { benchRows(); }
void TestSharedMemoryKvs::benchUpdate()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smkvs;
    QVERIFY(fillKvs(smkvs, d));

    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        smkvs.set(d.keys[i], d.values[(i + 1) % num], 3600);  // overwrite with another size
    }
    setResult(timer.nsecsElapsed(), num);

    QCOMPARE(smkvs.count(), (uint)num);
    for (int i = 0; i < num; i++) {
        QCOMPARE(smkvs.get(d.keys[i]), d.values[(i + 1) % num]);
    }
    smkvs.clear();
}


void TestSharedMemoryKvs::benchRemoveInsert_data() { benchRows(); }
void TestSharedMemoryKvs::benchRemoveInsert()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smkvs;
    QVERIFY(fillKvs(smkvs, d));

    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i += 2) {
        smkvs.remove(d.keys[i]);
        smkvs.set(d.missKeys[i], d.values[i], 3600);
    }
    setResult(timer.nsecsElapsed(), num);  // num/2 removes + num/2 inserts

    QCOMPARE(smkvs.count(), (uint)num);
    for (int i = 0; i < num; i++) {
        if (i % 2 == 0) {
            QCOMPARE(smkvs.get(d.keys[i]), QByteArray());
            QCOMPARE(smkvs.get(d.missKeys[i]), d.values[i]);
        } else {
            QCOMPARE(smkvs.get(d.keys[i]), d.values[i]);
        }
    }
    smkvs.clear();
}


void TestSharedMemoryKvs::benchGetParallel_data()
{
    QTest::addColumn<int>("num");
    QTest::addColumn<int>("procs");
    QTest::newRow("100k-1proc") << 100000 << 1;
    QTest::newRow("100k-2procs") << 100000 << 2;
    QTest::newRow("100k-4procs") << 100000 << 4;
    QTest::newRow("100k-8procs") << 100000 << 8;
}


void TestSharedMemoryKvs::benchGetParallel()
{
    //
    // Gets by multiple processes at the same time.
    //  Result: wall-clock time / total operations of all processes
    //  (smaller is better; it is halved if throughput doubles)
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    QFETCH(int, num);
    QFETCH(int, procs);
    const auto &d = benchData(num);
    TSharedMemoryKvs smkvs;
    QVERIFY(fillKvs(smkvs, d));

    int pipefd[2];
    QCOMPARE(pipe(pipefd), 0);

    QList<pid_t> pids;
    for (int p = 0; p < procs; p++) {
        pid_t pid = fork();
        if (pid == 0) {
            char c;
            ::close(pipefd[1]);
            if (::read(pipefd[0], &c, 1) < 0) {  // waits for start
                _exit(2);
            }
            TSharedMemoryKvs kvs;
            for (int i = 0; i < num; i++) {
                int idx = (i * 7 + p * 13) % num;
                if (kvs.get(d.keys[idx]).size() != d.values[idx].size()) {
                    _exit(1);
                }
            }
            _exit(0);
        }
        QVERIFY(pid > 0);
        pids << pid;
    }

    ::close(pipefd[0]);
    QElapsedTimer timer;
    timer.start();
    ::close(pipefd[1]);  // starts all

    bool ok = true;
    for (pid_t pid : pids) {
        int status = 0;
        waitpid(pid, &status, 0);
        ok &= (WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    setResult(timer.nsecsElapsed(), num * procs);
    QVERIFY(ok);
    smkvs.clear();
#endif
}

void TestSharedMemoryKvs::benchGetLargeValue_data()
{
    QTest::addColumn<int>("valueSize");
    QTest::addColumn<bool>("hit");
    QTest::newRow("256B-hit") << 256 << true;
    QTest::newRow("16KB-hit") << 16 * 1024 << true;
    QTest::newRow("64KB-hit") << 64 * 1024 << true;
    QTest::newRow("256B-miss") << 256 << false;
    QTest::newRow("16KB-miss") << 16 * 1024 << false;
    QTest::newRow("64KB-miss") << 64 * 1024 << false;
}


void TestSharedMemoryKvs::benchGetLargeValue()
{
    //
    // Gets with large values. The cost of a miss should not depend on
    // the size of values, since no value needs to be read.
    //
    QFETCH(int, valueSize);
    QFETCH(bool, hit);
    constexpr int NUM = 3000;  // 3000 x 64KB = 192MB
    std::mt19937 gen(valueSize);
    QList<QByteArray> keys, missKeys;
    const QByteArray value(valueSize, 'v');

    TSharedMemoryKvs smkvs;
    smkvs.clear();
    for (int i = 0; i < NUM; i++) {
        keys << randomBytes(gen, 20);
        missKeys << randomBytes(gen, 20);
        QVERIFY(smkvs.set(keys[i], value, 3600));
    }

    const auto &targets = hit ? keys : missKeys;
    qint64 total = 0;
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < NUM; i++) {
        total += smkvs.get(targets[i]).size();
    }
    setResult(timer.nsecsElapsed(), NUM);

    QCOMPARE(total, hit ? (qint64)NUM * valueSize : 0);
    smkvs.clear();
}


void TestSharedMemoryKvs::benchGc_data()
{
    QTest::addColumn<int>("num");
    QTest::newRow("10k") << 10000;
    QTest::newRow("100k") << 100000;
    QTest::newRow("300k") << 300000;
}


void TestSharedMemoryKvs::benchGc()
{
    //
    // Time of one gc() call with no expired item (nsecs per call), which
    // checks only a part of the items.
    //
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smkvs;
    QVERIFY(fillKvs(smkvs, d));

    QElapsedTimer timer;
    timer.start();
    smkvs.gc();
    setResult(timer.nsecsElapsed(), 1);

    QCOMPARE(smkvs.count(), (uint)num);
    smkvs.clear();
}


void TestSharedMemoryKvs::benchSetMaxLatency_data()
{
    QTest::addColumn<int>("num");
    QTest::newRow("100k") << 100000;
    QTest::newRow("300k") << 300000;
}


void TestSharedMemoryKvs::benchSetMaxLatency()
{
    //
    // The worst latency of one set() while inserting items
    // (nsecs per call). Rehash makes a spike.
    //
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smkvs;
    smkvs.clear();

    qint64 maxNsecs = 0;
    QElapsedTimer timer;
    for (int i = 0; i < num; i++) {
        timer.start();
        smkvs.set(d.keys[i], d.values[i], 3600);
        maxNsecs = std::max(maxNsecs, timer.nsecsElapsed());
    }
    setResult(maxNsecs, 1);

    QCOMPARE(smkvs.count(), (uint)num);
    smkvs.clear();
}


void TestSharedMemoryKvs::benchMixedParallel_data()
{
    QTest::addColumn<int>("procs");
    QTest::newRow("1proc") << 1;
    QTest::newRow("2procs") << 2;
    QTest::newRow("4procs") << 4;
    QTest::newRow("8procs") << 8;
}


void TestSharedMemoryKvs::benchMixedParallel()
{
    //
    // 90% get and 10% set by multiple processes at the same time.
    //  Result: wall-clock time / total operations of all processes
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    QFETCH(int, procs);
    constexpr int NUM = 100000;
    const auto &d = benchData(NUM);
    TSharedMemoryKvs smkvs;
    QVERIFY(fillKvs(smkvs, d));

    int pipefd[2];
    QCOMPARE(pipe(pipefd), 0);

    QList<pid_t> pids;
    for (int p = 0; p < procs; p++) {
        pid_t pid = fork();
        if (pid == 0) {
            char c;
            ::close(pipefd[1]);
            if (::read(pipefd[0], &c, 1) < 0) {  // waits for start
                _exit(2);
            }
            TSharedMemoryKvs kvs;
            for (int i = 0; i < NUM; i++) {
                int idx = (i * 7 + p * 13) % NUM;
                if (i % 10 == 0) {
                    if (!kvs.set(d.keys[idx], d.values[idx], 3600)) {
                        _exit(1);
                    }
                } else if (kvs.get(d.keys[idx]).size() != d.values[idx].size()) {
                    _exit(1);
                }
            }
            _exit(0);
        }
        QVERIFY(pid > 0);
        pids << pid;
    }

    ::close(pipefd[0]);
    QElapsedTimer timer;
    timer.start();
    ::close(pipefd[1]);  // starts all

    bool ok = true;
    for (pid_t pid : pids) {
        int status = 0;
        waitpid(pid, &status, 0);
        ok &= (WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    setResult(timer.nsecsElapsed(), NUM * procs);
    QVERIFY(ok);
    smkvs.clear();
#endif
}


void TestSharedMemoryKvs::testGrowOutOfMemory()
{
    //
    // When no memory can be allocated for the hash table to grow, the KVS
    // must keep working with the current table.
    //
    TSharedMemoryKvs smkvs;
    smkvs.clear();

    auto key = [](int i) { return QByteArray("key") + QByteArray::number(i); };

    // Inserts items until the next insertions need memory for the table,
    // i.e. the number of slots reaches a power of 2 (2 slots may be added at once)
    int num = 0;
    while (smkvs.loadFactor() < 0.69 || !(std::has_single_bit(smkvs.tableSize()) || std::has_single_bit(smkvs.tableSize() + 1))) {
        QVERIFY(smkvs.set(key(num++), "v", 100));
    }
    const uint tableSize = std::bit_ceil(smkvs.tableSize());

    // Fills up the memory by overwriting values of the first items,
    // which does not change the number of items
    constexpr int NUM_FILLERS = 300;
    QVERIFY(num > NUM_FILLERS);
    int filler = 0;
    for (int size = 4 * 1024 * 1024; size >= 8 * 1024 && filler < NUM_FILLERS; size /= 2) {
        const QByteArray value(size, 'x');
        while (filler < NUM_FILLERS && smkvs.set(key(filler), value, 100)) {
            filler++;
        }
    }
    QVERIFY2(filler < NUM_FILLERS, "memory not filled up");
    QCOMPARE(smkvs.count(), (uint)num);

    // These insertions make the table grow, but there is no memory for it
    constexpr int NUM_TRIGGERS = 10;
    int triggered = 0;
    while (triggered < NUM_TRIGGERS && smkvs.set("trigger" + QByteArray::number(triggered), "v", 100)) {
        triggered++;
    }
    QVERIFY(smkvs.tableSize() <= tableSize);
    QCOMPARE(smkvs.count(), (uint)(num + triggered));

    // Checks that all items are still accessible
    for (int i = 0; i < num; i++) {
        auto val = smkvs.get(key(i));
        if (i < filler) {
            QVERIFY(val.size() >= 8 * 1024);
        } else {
            QCOMPARE(val, QByteArray("v"));
        }
    }
    for (int i = 0; i < triggered; i++) {
        QCOMPARE(smkvs.get("trigger" + QByteArray::number(i)), QByteArray("v"));
    }

    // The table grows again when the memory is available
    for (int i = 0; i < filler; i++) {
        QVERIFY(smkvs.remove(key(i)));
    }
    for (int i = 0; i < NUM_FILLERS * 2; i++) {
        QVERIFY(smkvs.set(key(num + i), "v", 100));
    }
    QVERIFY(smkvs.tableSize() > tableSize);
    for (int i = filler; i < num + NUM_FILLERS * 2; i++) {
        QCOMPARE(smkvs.get(key(i)), QByteArray("v"));
    }

    smkvs.clear();
    QCOMPARE(smkvs.count(), 0U);
    QVERIFY(smkvs.set("after", "v", 100));  // memory is available again
    QCOMPARE(smkvs.get("after"), QByteArray("v"));
    smkvs.clear();
}

void TestSharedMemoryKvs::testLockHeldByDeadProcess()
{
    //
    // A process died while holding the write lock;
    // the lock must be recovered.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    int pipefd[2];
    QCOMPARE(pipe(pipefd), 0);

    pid_t pid = fork();
    if (pid == 0) {
        ::close(pipefd[0]);
        TSharedMemoryKvs kvs;
        kvs.lock();
        if (::write(pipefd[1], "L", 1) < 0) {  // notifies locked
            _exit(2);
        }
        _exit(0);  // dies without unlocking
    }
    QVERIFY(pid > 0);
    ::close(pipefd[1]);

    char c;
    QCOMPARE(::read(pipefd[0], &c, 1), (ssize_t)1);
    ::close(pipefd[0]);
    waitpid(pid, nullptr, 0);  // the holder has died

    TSharedMemoryKvs smkvs;
    QElapsedTimer timer;
    timer.start();
    smkvs.lock();
    qint64 msecs = timer.elapsed();
    smkvs.unlock();

    QVERIFY2(msecs < 5000, qPrintable(QString("lock not recovered for %1 msecs").arg(msecs)));

    // The KVS works after the recovery
    QVERIFY(smkvs.set("afterdead", "v", 10));
    QCOMPARE(smkvs.get("afterdead"), QByteArray("v"));
    QVERIFY(smkvs.remove("afterdead"));
#endif
}


void TestSharedMemoryKvs::testLockHeldByLiveProcess()
{
    //
    // A live process holds the write lock longer than 1 second;
    // the lock must not be taken from it.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    constexpr int HOLD_MSECS = 2500;
    int pipefd[2];
    QCOMPARE(pipe(pipefd), 0);

    pid_t pid = fork();
    if (pid == 0) {
        ::close(pipefd[0]);
        TSharedMemoryKvs kvs;
        kvs.lock();
        if (::write(pipefd[1], "L", 1) < 0) {  // notifies locked
            _exit(2);
        }
        Tf::msleep(HOLD_MSECS);  // e.g. a long clear()
        kvs.unlock();
        _exit(0);
    }
    QVERIFY(pid > 0);
    ::close(pipefd[1]);

    char c;
    QCOMPARE(::read(pipefd[0], &c, 1), (ssize_t)1);
    ::close(pipefd[0]);

    TSharedMemoryKvs smkvs;
    QElapsedTimer timer;
    timer.start();
    smkvs.lock();  // must wait until the holder unlocks
    qint64 msecs = timer.elapsed();
    smkvs.unlock();
    waitpid(pid, nullptr, 0);

    QVERIFY2(msecs >= HOLD_MSECS - 500, qPrintable(QString("lock taken from the holder after %1 msecs").arg(msecs)));
#endif
}


#ifdef Q_OS_UNIX
// Forks a child that takes the write lock, calls func and dies without unlocking.
// Returns after the child has died.
template <typename Func>
static bool dieHoldingLock(Func func)
{
    pid_t pid = fork();
    if (pid == 0) {
        TSharedMemoryKvs kvs;
        kvs.lock();
        func(kvs);
        _exit(0);  // dies without unlocking
    }
    if (pid < 0) {
        return false;
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#endif


void TestSharedMemoryKvs::testClearedAfterWriterDied_data()
{
    QTest::addColumn<bool>("readFirst");
    QTest::newRow("get first") << true;
    QTest::newRow("set first") << false;
}


void TestSharedMemoryKvs::testClearedAfterWriterDied()
{
    //
    // A process died while holding the write lock, so the data may be
    // half-written. The next process taking the lock must clear the KVS.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    QFETCH(bool, readFirst);
    constexpr int NUM = 100;
    auto key = [](int i) { return QByteArray("died") + QByteArray::number(i); };

    TSharedMemoryKvs smkvs;
    smkvs.clear();
    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.set(key(i), "v", 100));
    }
    QCOMPARE(smkvs.count(), (uint)NUM);

    QVERIFY(dieHoldingLock([](TSharedMemoryKvs &) {}));

    // The first operation after the death takes the read or write lock
    if (readFirst) {
        QVERIFY(smkvs.get(key(0)).isEmpty());
    } else {
        QVERIFY(smkvs.set("first", "v", 100));
    }

    QCOMPARE(smkvs.count(), readFirst ? 0U : 1U);
    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.get(key(i)).isEmpty());
    }

    // The KVS works after the recovery
    QVERIFY(smkvs.set("afterdied", "v", 10));
    QCOMPARE(smkvs.get("afterdied"), QByteArray("v"));
    smkvs.clear();
#endif
}


// Value of the key at the version; its length varies with the version
static QByteArray versionedValue(int key, int version)
{
    QByteArray value = "ck" + QByteArray::number(key) + ":" + QByteArray::number(version) + ":";
    int len = 50 + (version * 37) % 3000;
    value.append(len, (char)('a' + (key + version) % 26));
    return value;
}


// Checks that the value is one of the versioned values of the key
static bool isValidValue(int key, const QByteArray &value)
{
    QByteArray prefix = "ck" + QByteArray::number(key) + ":";
    if (!value.startsWith(prefix)) {
        return false;
    }
    int end = value.indexOf(':', prefix.length());
    bool ok;
    int version = value.mid(prefix.length(), end - prefix.length()).toInt(&ok);
    return ok && value == versionedValue(key, version);
}


void TestSharedMemoryKvs::testConcurrentReadWrite()
{
    //
    // Readers read without the lock while writers set and remove the
    // items. A reader must not get a torn value, mixing old and new data.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    constexpr int NUM_KEYS = 1000;
    constexpr int WRITERS = 2;
    constexpr int READERS = 4;
    constexpr int MSECS = 1500;
    auto key = [](int i) { return QByteArray("ck") + QByteArray::number(i); };

    TSharedMemoryKvs smkvs;
    smkvs.clear();
    for (int i = 0; i < NUM_KEYS; i++) {
        QVERIFY(smkvs.set(key(i), versionedValue(i, 0), 100));
    }

    QList<pid_t> pids;
    for (int p = 0; p < WRITERS + READERS; p++) {
        pid_t pid = fork();
        if (pid == 0) {
            TSharedMemoryKvs kvs;
            std::mt19937 gen(p);
            QElapsedTimer timer;
            timer.start();
            int version = 0;
            int hits = 0;

            while (timer.elapsed() < MSECS) {
                int k = gen() % NUM_KEYS;
                if (p < WRITERS) {
                    if (gen() % 10 == 0) {
                        kvs.remove(key(k));
                    } else {
                        kvs.set(key(k), versionedValue(k, ++version), 100);
                    }
                } else {
                    QByteArray value = kvs.get(key(k));
                    if (!value.isEmpty()) {
                        if (!isValidValue(k, value)) {
                            _exit(1);  // torn value
                        }
                        hits++;
                    }
                }
            }
            _exit((p >= WRITERS && hits == 0) ? 2 : 0);
        }
        QVERIFY(pid > 0);
        pids << pid;
    }

    for (int p = 0; p < pids.count(); p++) {
        int status = 0;
        waitpid(pids[p], &status, 0);
        QVERIFY2(WIFEXITED(status), qPrintable(QString("process %1 crashed").arg(p)));
        QVERIFY2(WEXITSTATUS(status) != 1, qPrintable(QString("process %1 got a torn value").arg(p)));
        QVERIFY2(WEXITSTATUS(status) == 0, qPrintable(QString("process %1 got no value").arg(p)));
    }
    smkvs.clear();
#endif
}


#ifdef Q_OS_UNIX
// Returns why the child process ended, from the status of waitpid()
static QByteArray exitReason(int status)
{
    if (WIFSIGNALED(status)) {
        // SIGALRM means that the time limit set by alarm() was exceeded
        return "killed by signal " + QByteArray::number(WTERMSIG(status)) + " (" + ::strsignal(WTERMSIG(status)) + ")";
    }
    return "exit code " + QByteArray::number(WEXITSTATUS(status));
}


// Memory shared with the forked processes
struct SharedCounter {
    std::atomic<int> *value {nullptr};

    SharedCounter()
    {
        void *p = mmap(nullptr, sizeof(*value), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
        value = (p != MAP_FAILED) ? new (p) std::atomic<int>(0) : nullptr;
    }
    ~SharedCounter()
    {
        if (value) {
            munmap((void *)value, sizeof(*value));
        }
    }
};
#endif


void TestSharedMemoryKvs::testGrowGradually()
{
    //
    // The hash table must grow little by little, not to hold the lock
    // long, and every item must be accessible at any stage of it.
    //
    TSharedMemoryKvs kvs;
    kvs.clear();
    const uint initialSize = kvs.tableSize();
    const int NUM = std::max(20000u, initialSize + initialSize / 2);
    auto key = [](int i) { return QByteArray("grow") + QByteArray::number(i); };

    std::mt19937 gen(99);
    QHash<QByteArray, QByteArray> model;
    uint tableSize = initialSize;
    uint maxGrowth = 0;

    for (int i = 0; i < NUM; i++) {
        QVERIFY(kvs.set(key(i), QByteArray::number(i), 1000));
        model.insert(key(i), QByteArray::number(i));
        maxGrowth = std::max(maxGrowth, kvs.tableSize() - tableSize);
        tableSize = kvs.tableSize();

        // Accesses some items in the middle of the growth
        for (int n = 0; n < 5; n++) {
            auto k = key(gen() % (i + 1));
            QCOMPARE(kvs.get(k), model.value(k));
        }
        if (i % 10 == 0) {
            auto k = key(gen() % (i + 1));
            QCOMPARE(kvs.remove(k), model.remove(k));
            QVERIFY(kvs.get(k).isEmpty());
        }
        QCOMPARE(kvs.count(), (uint)model.count());
    }

    for (int i = 0; i < NUM; i++) {
        QCOMPARE(kvs.get(key(i)), model.value(key(i)));
    }
    QVERIFY(tableSize > initialSize);
    QVERIFY(kvs.loadFactor() < 1.1);
    QVERIFY2(maxGrowth <= 4, qPrintable(QString("table grew by %1 slots at once").arg(maxGrowth)));
    kvs.clear();
}


// Checks that the filter of every slot consists of the bits of the items in it.
// A missing bit loses items, and an unnecessary bit slows down the search.
// Returns an error message, or an empty string if it is correct.
static QString checkSlotFilters(TSharedMemoryKvs &kvs)
{
    // Same layout as hash_header_t and item_t in tsharedmemorykvs.cpp
    struct header_t {
        uintptr_t segments[22];
        uint tableSize;
    };
    constexpr uint FIRST_SEGMENT_SIZE = 1024;
    constexpr uint64_t OFFSET_MASK = (1ULL << 48) - 1;

    TSharedMemoryKvsDriver driver;
    if (!driver.open("tfcache.shm") || !kvs.lock()) {
        return "not locked";
    }

    auto *header = (header_t *)driver.origin();
    QString error;
    uint count = 0;

    for (uint i = 0; i < header->tableSize && error.isEmpty(); i++) {
        const int n = (i < FIRST_SEGMENT_SIZE) ? 0 : std::bit_width(i / FIRST_SEGMENT_SIZE);
        const uint start = n ? FIRST_SEGMENT_SIZE << (n - 1) : 0;
        const uint64_t slot = ((uint64_t *)((char *)header + header->segments[n]))[i - start];

        uint64_t filter = 0;
        for (uint64_t g = slot & OFFSET_MASK; g; count++) {
            const uint64_t next = *(uint64_t *)((char *)header + g);  // the upper 16 bits are those of the hash
            filter |= 1ULL << (next >> 60);
            g = next & OFFSET_MASK;
        }
        if ((slot >> 48) != filter) {
            error = QString("slot %1: filter %2, expected %3").arg(i).arg(slot >> 48, 0, 16).arg(filter, 0, 16);
        }
    }
    if (error.isEmpty() && count != kvs.count()) {
        error = QString("%1 items found, expected %2").arg(count).arg(kvs.count());
    }
    kvs.unlock();
    return error;
}


void TestSharedMemoryKvs::testSlotFilter()
{
    constexpr int NUM = 30000;
    auto key = [](int i) { return QByteArray("sf") + QByteArray::number(i); };

    TSharedMemoryKvs smkvs;
    smkvs.clear();
    QCOMPARE(checkSlotFilters(smkvs), QString());

    // Adds more items than the slots, to make the table grow
    const int num = std::max((uint)NUM, smkvs.tableSize());
    for (int i = 0; i < num; i++) {
        QVERIFY(smkvs.set(key(i), "v", (i % 3) ? 1000 : 1));
    }
    QCOMPARE(checkSlotFilters(smkvs), QString());

    // Overwrites
    for (int i = 1; i < num; i += 3) {
        QVERIFY(smkvs.set(key(i), "value2", 1000));
    }
    QCOMPARE(checkSlotFilters(smkvs), QString());

    // Removes
    for (int i = 1; i < num; i += 6) {
        QVERIFY(smkvs.remove(key(i)));
        QVERIFY(!smkvs.remove(key(i)));
    }
    QCOMPARE(checkSlotFilters(smkvs), QString());

    // Adds items to the slots containing expired items
    Tf::msleep(1100);
    for (int i = 0; i < 2000; i++) {
        QVERIFY(smkvs.set("new" + QByteArray::number(i), "v", 1000));
    }
    QCOMPARE(checkSlotFilters(smkvs), QString());

    // Checks all the slots
    for (uint i = 0; i <= smkvs.tableSize() / 1024; i++) {
        smkvs.gc();
    }
    QCOMPARE(checkSlotFilters(smkvs), QString());

    // Removes by the iterator
    int n = 0;
    for (auto it = smkvs.begin(); it != smkvs.end(); ++it) {
        if (it.key().startsWith("new") && (n++ % 2)) {
            it.remove();
        }
    }
    QCOMPARE(n, 2000);
    QCOMPARE(checkSlotFilters(smkvs), QString());

    for (int i = 0; i < num; i++) {
        const QByteArray expected = (i % 3 == 0 || i % 6 == 1) ? "" : (i % 3 == 1) ? "value2" : "v";
        QCOMPARE(smkvs.get(key(i)), expected);
    }

    smkvs.clear();
    QCOMPARE(checkSlotFilters(smkvs), QString());
}


void TestSharedMemoryKvs::testReadWhileGrowing()
{
    //
    // Readers without the lock must find the items stored already, while a
    // writer adds items and the hash table grows.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    constexpr int NUM = 200000;
    constexpr int READERS = 4;
    auto key = [](int i) { return QByteArray("rg") + QByteArray::number(i); };

    SharedCounter stored;
    QVERIFY(stored.value);
    TSharedMemoryKvs smkvs;
    smkvs.clear();

    QList<pid_t> pids;
    for (int p = 0; p < READERS; p++) {
        pid_t pid = fork();
        if (pid == 0) {
            alarm(60);  // in case of hang up
            TSharedMemoryKvs kvs;
            std::mt19937 gen(p);
            int num = 0;
            while ((num = stored.value->load()) < NUM) {
                if (num > 0) {
                    int k = gen() % num;
                    if (kvs.get(key(k)) != QByteArray::number(k)) {
                        _exit(1);
                    }
                    if (!kvs.get("none" + QByteArray::number(k)).isEmpty()) {
                        _exit(1);
                    }
                }
            }
            _exit(0);
        }
        QVERIFY(pid > 0);
        pids << pid;
    }

    bool ok = true;
    for (int i = 0; i < NUM; i++) {
        ok &= smkvs.set(key(i), QByteArray::number(i), 1000);
        stored.value->store(i + 1);
    }

    for (pid_t pid : pids) {
        int status = 0;
        waitpid(pid, &status, 0);
        QVERIFY2(WIFEXITED(status), "reader crashed or hung up");
        QCOMPARE(WEXITSTATUS(status), 0);
    }
    QVERIFY(ok);
    QCOMPARE(smkvs.count(), (uint)NUM);
    smkvs.clear();
#endif
}


void TestSharedMemoryKvs::testGcWhileGrowing()
{
    //
    // gc() must remove all the expired items and nothing else, while
    // another process adds items and the hash table grows.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    constexpr int NUM = 50000;
    auto key = [](const char *prefix, int i) { return QByteArray(prefix) + QByteArray::number(i); };

    SharedCounter started;
    QVERIFY(started.value);
    TSharedMemoryKvs smkvs;
    smkvs.clear();

    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.set(key("short", i), "s", 1));
        QVERIFY(smkvs.set(key("long", i), "l", 1000));
    }
    Tf::msleep(1100);

    pid_t pid = fork();
    if (pid == 0) {
        alarm(60);  // in case of hang up
        TSharedMemoryKvs kvs;
        started.value->store(1);
        for (int i = 0; i < NUM * 2; i++) {
            if (!kvs.set(key("new", i), "n", 1000)) {
                _exit(1);
            }
        }
        _exit(0);
    }
    QVERIFY(pid > 0);
    while (!started.value->load()) {
        Tf::msleep(1);
    }

    int status = 0;
    while (waitpid(pid, &status, WNOHANG) == 0) {
        smkvs.gc();
        ::usleep(100);  // lets the other process take the lock, which gc() in a tight loop can keep taking
    }
    QVERIFY2(WIFEXITED(status) && WEXITSTATUS(status) == 0, exitReason(status).data());

    QVERIFY(gcUntil(smkvs, NUM * 3));
    for (int i = 0; i < NUM; i++) {
        QCOMPARE(smkvs.get(key("long", i)), QByteArray("l"));
        QVERIFY(smkvs.get(key("short", i)).isEmpty());
    }
    for (int i = 0; i < NUM * 2; i++) {
        QCOMPARE(smkvs.get(key("new", i)), QByteArray("n"));
    }
    smkvs.clear();
#endif
}


void TestSharedMemoryKvs::testGcDoesNotBlockOthers()
{
    //
    // Other processes must be able to store items while gc() removes many
    // expired items, since it releases the lock at intervals.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    constexpr int NUM = 300000;
    SharedCounter sets, finished;
    QVERIFY(sets.value && finished.value);
    TSharedMemoryKvs smkvs;
    smkvs.clear();
    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.set("gb" + QByteArray::number(i), "v", 1));
    }
    Tf::msleep(2100);  // all expired

    pid_t pid = fork();
    if (pid == 0) {
        alarm(60);  // in case of hang up
        TSharedMemoryKvs kvs;
        while (!finished.value->load()) {
            if (!kvs.set("probe", "v", 1000)) {
                _exit(1);
            }
            sets.value->fetch_add(1);
            ::usleep(20);
        }
        _exit(0);
    }
    QVERIFY(pid > 0);
    while (sets.value->load() < 10) {
        Tf::msleep(1);
    }

    // Counts only the items stored during gc(). The interval lets the other
    // process take the lock, which gc() called in a tight loop can keep taking.
    int during = 0;
    QElapsedTimer timer;
    timer.start();
    while (smkvs.count() > 1 && timer.elapsed() < 20000) {
        const int before = sets.value->load();
        smkvs.gc();
        during += sets.value->load() - before;
        Tf::msleep(1);
    }
    finished.value->store(1);

    int status = 0;
    waitpid(pid, &status, 0);
    QVERIFY2(WIFEXITED(status) && WEXITSTATUS(status) == 0, exitReason(status).data());
    QCOMPARE(smkvs.count(), (uint)1);
    QVERIFY2(during >= 20, qPrintable(QString("only %1 items stored during gc()").arg(during)));
    smkvs.clear();
#endif
}


void TestSharedMemoryKvs::testGcIsPartial()
{
    //
    // gc() is called while storing an item in the cache, so one call must
    // check only a part of the items, unless many of them have expired.
    //
    constexpr int NUM = 300000;
    TSharedMemoryKvs smkvs;
    smkvs.clear();
    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.set("gp" + QByteArray::number(i), "v", (i % 10) ? 1000 : 1));
    }
    Tf::msleep(1100);

    for (int i = 0; i < 10; i++) {
        const uint before = smkvs.count();
        smkvs.gc();
        const uint removed = before - smkvs.count();
        QVERIFY2(removed < NUM / 10 / 10, qPrintable(QString("%1 items removed at once").arg(removed)));
    }
    QVERIFY(smkvs.count() < NUM);  // some are removed
    QVERIFY(gcUntil(smkvs, NUM - NUM / 10));
    smkvs.clear();
}


void TestSharedMemoryKvs::testGcRemovesAll()
{
    //
    // Repeated gc() must remove all the expired items and nothing else.
    //
    constexpr int NUM = 50000;
    auto key = [](const char *prefix, int i) { return QByteArray(prefix) + QByteArray::number(i); };

    TSharedMemoryKvs smkvs;
    smkvs.clear();
    for (int i = 0; i < NUM; i++) {
        QVERIFY(smkvs.set(key("short", i), "s", 1));
        QVERIFY(smkvs.set(key("long", i), "l", 1000));
    }
    Tf::msleep(1100);

    // More items than those in the least slots, about 360, are removed at once,
    // since many items have expired. Some calls may stop by the time limit.
    uint maxRemoved = 0;
    for (int i = 0; i < 10; i++) {
        const uint before = smkvs.count();
        smkvs.gc();
        maxRemoved = std::max(maxRemoved, before - smkvs.count());
    }
    QVERIFY2(maxRemoved > 500, qPrintable(QString("only %1 items removed").arg(maxRemoved)));

    QVERIFY(gcUntil(smkvs, NUM));
    for (int i = 0; i < NUM; i++) {
        QCOMPARE(smkvs.get(key("long", i)), QByteArray("l"));
    }

    // Items expiring later are also removed after the end of the table
    for (int i = 0; i < 1000; i++) {
        QVERIFY(smkvs.set(key("short", i), "s", 1));
    }
    Tf::msleep(1100);
    QVERIFY(gcUntil(smkvs, NUM));
    smkvs.clear();
    smkvs.gc();  // empty
    QCOMPARE(smkvs.count(), 0U);
}


void TestSharedMemoryKvs::testGcByProcesses()
{
    //
    // Some processes call gc() while storing items which expire soon, as
    // in the cache. The expired items must not keep increasing.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    constexpr int PROCS = 4;
    constexpr int MSECS = 4000;
    TSharedMemoryKvs smkvs;
    smkvs.clear();
    for (int i = 0; i < 10000; i++) {
        QVERIFY(smkvs.set("long" + QByteArray::number(i), "l", 1000));
    }

    SharedCounter sets;
    QVERIFY(sets.value);
    QList<pid_t> pids;
    for (int p = 0; p < PROCS; p++) {
        pid_t pid = fork();
        if (pid == 0) {
            alarm(60);  // in case of hang up
            TSharedMemoryKvs kvs;
            QElapsedTimer timer;
            timer.start();
            int n = 0;
            while (timer.elapsed() < MSECS) {
                if (!kvs.set("p" + QByteArray::number(p) + "-" + QByteArray::number(n++), "v", 1)) {
                    _exit(1);
                }
                if (n % 1000 == 0) {
                    kvs.gc();
                    ::usleep(5000);
                }
            }
            sets.value->fetch_add(n);
            _exit(0);
        }
        QVERIFY(pid > 0);
        pids << pid;
    }
    for (pid_t pid : pids) {
        int status = 0;
        waitpid(pid, &status, 0);
        QVERIFY2(WIFEXITED(status) && WEXITSTATUS(status) == 0, exitReason(status).data());
    }

    // The items of the last second are alive, i.e. a quarter of all
    const int total = sets.value->load();
    QVERIFY2(smkvs.count() < 10000 + (uint)total * 0.6, qPrintable(QString("%1 items left of %2").arg(smkvs.count()).arg(total)));
    for (int i = 0; i < 10000; i++) {
        QCOMPARE(smkvs.get("long" + QByteArray::number(i)), QByteArray("l"));
    }
    smkvs.clear();
#endif
}


void TestSharedMemoryKvs::testFormatVersion()
{
    //
    // The memory created by a version of another data format must not be
    // attached.
    //
    const QString name = "tfformattest.shm";
    QVERIFY(TSharedMemoryKvs::initialize(name, "MEMORY_SIZE=1M"));

    std::unique_ptr<TSharedMemoryAllocator> allocator(TSharedMemoryAllocator::attach(name));
    QVERIFY(allocator);
    allocator.reset();

    // Same layout as the beginning of program_break_header_t in tsharedmemoryallocator.cpp
    struct header_t {
        uintptr_t offsets[3];
        uint64_t checksum;
    };

    TSharedMemory memory(name);
    QVERIFY(memory.attach());
    ((header_t *)memory.data())->checksum = (uint64_t)memory.size() * memory.size();  // until 2.13.0
    allocator.reset(TSharedMemoryAllocator::attach(name));
    bool attached = (bool)allocator;
    allocator.reset();
    TSharedMemoryAllocator::unlink(name);
    QVERIFY2(!attached, "attached the memory of the old format");
}


void TestSharedMemoryKvs::testRelockInIterator()
{
    //
    // Operating the KVS while iterating it relocks by the same thread.
    // It must fail without releasing the lock held by the iterator.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    TSharedMemoryKvs smkvs;
    smkvs.clear();
    QVERIFY(smkvs.set("relock", "v", 100));

    int pipefd[2];
    QCOMPARE(pipe(pipefd), 0);
    pid_t pid = -1;
    bool getFailed = false;
    bool setFailed = false;
    int polled = -1;

    {
        auto it = smkvs.begin();  // locks
        QVERIFY(it != smkvs.end());
        getFailed = smkvs.get("relock").isEmpty();
        setFailed = !smkvs.set("relock2", "v", 100);

        pid = fork();
        if (pid == 0) {
            ::close(pipefd[0]);
            TSharedMemoryKvs kvs;
            kvs.lock();
            if (::write(pipefd[1], "L", 1) < 0) {  // notifies locked
                _exit(2);
            }
            kvs.unlock();
            _exit(0);
        }
        ::close(pipefd[1]);

        // The child must not take the lock while iterating
        struct pollfd pfd = {pipefd[0], POLLIN, 0};
        polled = poll(&pfd, 1, 500);
    }  // unlocks

    char c;
    QCOMPARE(::read(pipefd[0], &c, 1), (ssize_t)1);  // the child takes the lock
    ::close(pipefd[0]);
    waitpid(pid, nullptr, 0);

    QVERIFY2(getFailed, "get() succeeded while iterating");
    QVERIFY2(setFailed, "set() succeeded while iterating");
    QVERIFY2(polled == 0, "lock released while iterating");
    QCOMPARE(smkvs.get("relock"), QByteArray("v"));
    QVERIFY(smkvs.get("relock2").isEmpty());
    smkvs.clear();
#endif
}


void TestSharedMemoryKvs::testRecoverFromCorruption()
{
    //
    // A process died while writing the hash table and left it broken.
    // The following processes must not crash.
    //
#ifndef Q_OS_UNIX
    QSKIP("fork() not supported");
#else
    TSharedMemoryKvs smkvs;
    smkvs.clear();
    for (int i = 0; i < 100; i++) {
        QVERIFY(smkvs.set(QByteArray::number(i), "v", 100));
    }

    QVERIFY(dieHoldingLock([](TSharedMemoryKvs &kvs) {
        // Same layout as the beginning of hash_header_t in tsharedmemorykvs.cpp
        struct header_t {
            uintptr_t firstSegment;
        };
        constexpr uint FIRST_SEGMENT_SIZE = 1024;

        TSharedMemoryKvsDriver driver;
        driver.open("tfcache.shm");
        auto *header = (header_t *)driver.origin();
        auto *table = (uint64_t *)((char *)header + header->firstSegment);
        for (uint i = 0; i < std::min(FIRST_SEGMENT_SIZE, kvs.tableSize()); i++) {
            table[i] = (0xFFFFULL << 48) | (1ULL << 40);  // all bits of the filter, and points outside the mapping
        }
    }));

    // Operates the KVS in a grandchild so that a crash does not stop this test
    pid_t pid = fork();
    if (pid == 0) {
        alarm(10);  // in case of hang up
        TSharedMemoryKvs kvs;
        kvs.get("0");
        bool ok = kvs.set("aftercorrupt", "v", 10) && kvs.get("aftercorrupt") == "v";
        _exit(ok ? 0 : 1);
    }
    QVERIFY(pid > 0);

    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFSIGNALED(status)) {
        QFAIL(qPrintable(QString("crashed by signal %1").arg(WTERMSIG(status))));
    }
    QVERIFY2(WIFEXITED(status) && WEXITSTATUS(status) == 0, "KVS does not work after the recovery");
#endif
}

TF_TEST_MAIN(TestSharedMemoryKvs)
#include "sharedmemorykvs.moc"

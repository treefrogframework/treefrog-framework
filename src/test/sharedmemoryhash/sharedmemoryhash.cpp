#include <TfTest/TfTest>
#include "tsharedmemorykvs.h"
#include "tglobal.h"
#include <QElapsedTimer>
#include <random>
#ifdef Q_OS_UNIX
#include <sys/wait.h>
#include <unistd.h>
#endif


static QMap<QByteArray, QByteArray> qmap;
const QByteArray ckey = QUuid::createUuid().toByteArray();

class TestSharedMemoryHash : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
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
    void testCompareWithQMap();
    void testCompareIterator();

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

    // Run at the end since it fills up the memory (and may crash)
    void testRehashOutOfMemory();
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


void TestSharedMemoryHash::initTestCase()
{
    TSharedMemoryKvs::initialize("tfcache.shm", "MEMORY_SIZE=512M");

    TSharedMemoryKvs smhash;
    smhash.clear();
    QCOMPARE(smhash.count(), 0U);
    smhash.set(ckey, "value", 10);
}


void TestSharedMemoryHash::cleanupTestCase()
{
    TSharedMemoryKvs smhash;
    smhash.cleanup();
}

void TestSharedMemoryHash::testAlloc1_data()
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


void TestSharedMemoryHash::testAlloc1()
{
    //
    // Insert & Get
    //
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TSharedMemoryKvs smhash;
    QCOMPARE(smhash.get(key).isEmpty(), true);  // empty
    smhash.set(key, value, 10);
    auto val = smhash.get(key);
    QCOMPARE(val, value);
}


void TestSharedMemoryHash::testAlloc2_data()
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


void TestSharedMemoryHash::testAlloc2()
{
    //
    // Insert by same key and get
    //
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TSharedMemoryKvs smhash;
    uint num = smhash.count();
    smhash.set(key, value, 10);
    auto val = smhash.get(key);
    QCOMPARE(val, value);
    QCOMPARE(smhash.count(), num);
}


void TestSharedMemoryHash::testAlloc3_data()
{
    int d = 100;
    TSharedMemoryKvs smhash;

    while (smhash.loadFactor() < 0.2) {
        if (!smhash.set(QByteArray::number((uint)Tf::random(1000, 1000 + d++)), randomString(128), 10)) {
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


void TestSharedMemoryHash::testAlloc3()
{
    //
    // Insert and Remove
    //
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TSharedMemoryKvs smhash;
    uint num = smhash.count();
    QCOMPARE(smhash.get(key).isEmpty(), true);  // empty
    QVERIFY(smhash.set(key, value, 10));
    QCOMPARE(smhash.count(), num + 1);
    QVERIFY(smhash.remove(key));
    QCOMPARE(smhash.get(key), QByteArray());
    QCOMPARE(smhash.count(), num);
}


void TestSharedMemoryHash::testAlloc4()
{
    //
    // Checks timeout
    //

    int d = 100;
    TSharedMemoryKvs smhash;

    while (smhash.loadFactor() < 0.2) {
        if (!smhash.set(QByteArray::number((uint)Tf::random(1000, 1000 + d++)), randomString(128), 100)) {
            break;
        }
    }

    for (int i = 0; i < 3; i++) {
        auto key = QUuid::createUuid().toByteArray();
        int seconds = Tf::random(1, 2);

        QCOMPARE(smhash.get(key), QByteArray());  // empty
        smhash.set(key, "hoge", seconds);
        QVERIFY(!smhash.get(key).isEmpty());  // not empty
        Tf::msleep(seconds * 1000 + 20);
        auto val = smhash.get(key);
        QCOMPARE(val, QByteArray());  // timeout, empty
    }
}


void TestSharedMemoryHash::testInvalidArguments()
{
    TSharedMemoryKvs smhash;
    uint num = smhash.count();

    QVERIFY(!smhash.set(QByteArray(), "value", 10));  // empty key
    QVERIFY(!smhash.set("key-zero-sec", "value", 0));  // invalid expiry
    QVERIFY(!smhash.set("key-minus-sec", "value", -1));
    QCOMPARE(smhash.get(QByteArray()), QByteArray());
    QCOMPARE(smhash.get("key-zero-sec"), QByteArray());
    QVERIFY(!smhash.remove(QByteArray()));
    QCOMPARE(smhash.count(), num);
}


void TestSharedMemoryHash::testRemoveNotExist()
{
    TSharedMemoryKvs smhash;
    uint num = smhash.count();
    auto key = QUuid::createUuid().toByteArray();

    QVERIFY(!smhash.remove(key));
    QVERIFY(smhash.set(key, "value", 10));
    QVERIFY(smhash.remove(key));
    QVERIFY(!smhash.remove(key));  // removed already
    QCOMPARE(smhash.count(), num);
}


void TestSharedMemoryHash::testLargeValue()
{
    std::mt19937 gen(1);
    TSharedMemoryKvs smhash;
    uint num = smhash.count();
    auto key = QUuid::createUuid().toByteArray();
    auto large = randomBytes(gen, 4 * 1024 * 1024);  // 4MB

    QVERIFY(smhash.set(key, large, 10));
    QCOMPARE(smhash.get(key), large);
    QVERIFY(smhash.set(key, "small", 10));  // shrink
    QCOMPARE(smhash.get(key), QByteArray("small"));
    QVERIFY(smhash.set(key, large, 10));  // grow
    QCOMPARE(smhash.get(key), large);
    QCOMPARE(smhash.count(), num + 1);
    QVERIFY(smhash.remove(key));
    QCOMPARE(smhash.count(), num);
}


void TestSharedMemoryHash::testUpdateAfterRemove()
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

    TSharedMemoryKvs smhash;
    smhash.clear();

    for (int i = 0; i < NUM; i++) {
        QVERIFY(smhash.set(keys[i], "v1", 100));
    }
    for (int i = 0; i < NUM; i += 2) {
        QVERIFY(smhash.remove(keys[i]));  // makes deleted slots
    }
    for (int i = 1; i < NUM; i += 2) {
        QVERIFY(smhash.set(keys[i], "v2", 100));  // update
    }
    QCOMPARE(smhash.count(), (uint)NUM / 2);

    for (int i = 1; i < NUM; i += 2) {
        QCOMPARE(smhash.get(keys[i]), QByteArray("v2"));
        QVERIFY(smhash.remove(keys[i]));
    }

    int stale = 0;
    for (int i = 0; i < NUM; i++) {
        stale += !smhash.get(keys[i]).isEmpty();
    }
    QCOMPARE(stale, 0);
    QCOMPARE(smhash.count(), 0U);
}


void TestSharedMemoryHash::testRandomOperations()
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

    TSharedMemoryKvs smhash;
    smhash.clear();

    for (int i = 0; i < NUM_OPS; i++) {
        const QByteArray &key = keys[gen() % NUM_KEYS];
        uint op = gen() % 100;

        if (op < 45) {
            auto value = randomBytes(gen, 1 + gen() % 300);
            QVERIFY(smhash.set(key, value, 1000));
            model.insert(key, value);
        } else if (op < 70) {
            QCOMPARE(smhash.remove(key), model.remove(key));
        } else {
            QCOMPARE(smhash.get(key), model.value(key));
        }

        if (i % 10000 == 0) {
            QCOMPARE(smhash.count(), (uint)model.count());
        }
    }

    // Checks all keys
    for (const auto &key : keys) {
        QCOMPARE(smhash.get(key), model.value(key));
    }
    QCOMPARE(smhash.count(), (uint)model.count());

    // Checks by iterator
    int cnt = 0;
    for (auto it = smhash.begin(); it != smhash.end(); ++it) {
        QVERIFY(model.contains(it.key()));
        QCOMPARE(it.value(), model.value(it.key()));
        cnt++;
    }
    QCOMPARE(cnt, model.count());

    smhash.clear();
    QCOMPARE(smhash.count(), 0U);
}


void TestSharedMemoryHash::testExpireAndGc()
{
    constexpr int NUM = 1000;
    TSharedMemoryKvs smhash;
    smhash.clear();

    for (int i = 0; i < NUM; i++) {
        QVERIFY(smhash.set("short" + QByteArray::number(i), "value", 1));
        QVERIFY(smhash.set("long" + QByteArray::number(i), "value", 100));
    }
    QCOMPARE(smhash.count(), (uint)NUM * 2);

    Tf::msleep(1100);

    for (int i = 0; i < NUM; i++) {
        QCOMPARE(smhash.get("short" + QByteArray::number(i)), QByteArray());  // expired
        QCOMPARE(smhash.get("long" + QByteArray::number(i)), QByteArray("value"));
    }

    smhash.gc();
    QCOMPARE(smhash.count(), (uint)NUM);

    for (int i = 0; i < NUM; i++) {
        QCOMPARE(smhash.get("long" + QByteArray::number(i)), QByteArray("value"));
    }

    // Sets the expired keys again
    for (int i = 0; i < NUM; i++) {
        QVERIFY(smhash.set("short" + QByteArray::number(i), "value2", 100));
    }
    QCOMPARE(smhash.count(), (uint)NUM * 2);

    smhash.clear();
    QCOMPARE(smhash.count(), 0U);
}


void TestSharedMemoryHash::testLongExpiry()
{
    //
    // Expiry longer than 24.8 days (INT_MAX msecs) must not overflow
    //
    TSharedMemoryKvs smhash;
    uint num = smhash.count();

    const QList<int> secondsList = {
        30 * 24 * 3600,  // 30 days
        365 * 24 * 3600,  // 1 year
        INT_MAX,
    };

    for (int seconds : secondsList) {
        auto key = QUuid::createUuid().toByteArray();
        QVERIFY(smhash.set(key, "value", seconds));
        QVERIFY2(smhash.get(key) == QByteArray("value"), qPrintable(QString("expired immediately: %1 secs").arg(seconds)));
        QVERIFY(smhash.remove(key));
    }
    QCOMPARE(smhash.count(), num);
}


static void insert(uint count, float factor)
{
    QByteArray key, value;
    TSharedMemoryKvs smhash;

    while (smhash.count() < count || smhash.loadFactor() < factor) {
        key = randomString(Tf::random(10, 20));
        value = randomString(Tf::random(16, 128));

        qmap.insert(key, value);  // QMap

        bool ok = smhash.set(key, value, 1200);  // TSharedMemoryHash
        QVERIFY(ok);
        if (!ok) {
            break;
        }
    }
}


void TestSharedMemoryHash::testCompareWithQMap()
{
    // insert data
    insert(40000, 0.75);

    TSharedMemoryKvs smhash;

    // check values
    for (auto it = qmap.constBegin(); it != qmap.constEnd(); ++it) {
        auto res = smhash.get(it.key());
        QCOMPARE(res, it.value());
    }

    QCOMPARE(smhash.count(), (uint)qmap.count());

    // remove values
    for (QMutableMapIterator<QByteArray, QByteArray> it(qmap); it.hasNext();) {
        it.next();
        smhash.remove(it.key()); // remove
        it.remove();

        if (smhash.count() < 10000) {
            break;
        }
    }

    // check values
    for (auto it = qmap.constBegin(); it != qmap.constEnd(); ++it) {
        auto res = smhash.get(it.key());
        QCOMPARE(res, it.value());
    }

    QCOMPARE(smhash.count(), (uint)qmap.count());

    // insert data
    insert(40000, 0.75);

    // check values
    for (auto it = qmap.constBegin(); it != qmap.constEnd(); ++it) {
        auto res = smhash.get(it.key());
        QCOMPARE(res, it.value());
    }

    QCOMPARE(smhash.count(), (uint)qmap.count());

    smhash.clear();
    qmap.clear();
    QCOMPARE(smhash.count(), 0U);
}


void TestSharedMemoryHash::testCompareIterator()
{
    // insert data
    insert(40000, 0.75);

    TSharedMemoryKvs smhash;

    int cnt = 0;
    for (auto it = smhash.begin(); it != smhash.end(); ++it) {
        auto val = qmap.value(it.key());
        QCOMPARE(it.value(), val);
        cnt++;
    }
    QCOMPARE(cnt, qmap.count());

    for (auto it = qmap.begin(); it != qmap.end(); ++it) {
        auto val = smhash.get(it.key());
        QCOMPARE(it.value(), val);
    }

    // remove-check
    cnt = 0;
    for (auto it = smhash.begin(); it != smhash.end(); ++it) {
        auto val = qmap.value(it.key());
        if (val == it.value()) {
            it.remove();
            cnt++;
        }
    }
    QCOMPARE(cnt, qmap.count());
    QCOMPARE(smhash.count(), 0U);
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


static bool fillKvs(TSharedMemoryKvs &smhash, const BenchData &d)
{
    smhash.clear();
    for (int i = 0; i < d.keys.count(); i++) {
        if (!smhash.set(d.keys[i], d.values[i], 3600)) {
            return false;
        }
    }
    return smhash.count() == (uint)d.keys.count();
}


static void setResult(qint64 nsecs, int ops)
{
    QTest::setBenchmarkResult((qreal)nsecs / ops, QTest::WalltimeNanoseconds);
}


void TestSharedMemoryHash::benchSet_data() { benchRows(); }
void TestSharedMemoryHash::benchSet()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smhash;
    smhash.clear();

    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        smhash.set(d.keys[i], d.values[i], 3600);
    }
    setResult(timer.nsecsElapsed(), num);

    QCOMPARE(smhash.count(), (uint)num);
    for (int i = 0; i < num; i++) {
        QCOMPARE(smhash.get(d.keys[i]), d.values[i]);
    }
    smhash.clear();
}


void TestSharedMemoryHash::benchGetHit_data() { benchRows(); }
void TestSharedMemoryHash::benchGetHit()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smhash;
    QVERIFY(fillKvs(smhash, d));

    qint64 total = 0;
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        total += smhash.get(d.keys[i]).size();
    }
    setResult(timer.nsecsElapsed(), num);

    qint64 expected = 0;
    for (const auto &v : d.values) {
        expected += v.size();
    }
    QCOMPARE(total, expected);
    smhash.clear();
}


void TestSharedMemoryHash::benchGetMiss_data() { benchRows(); }
void TestSharedMemoryHash::benchGetMiss()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smhash;
    QVERIFY(fillKvs(smhash, d));

    qint64 total = 0;
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        total += smhash.get(d.missKeys[i]).size();
    }
    setResult(timer.nsecsElapsed(), num);

    QCOMPARE(total, 0);
    smhash.clear();
}


void TestSharedMemoryHash::benchUpdate_data() { benchRows(); }
void TestSharedMemoryHash::benchUpdate()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smhash;
    QVERIFY(fillKvs(smhash, d));

    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i++) {
        smhash.set(d.keys[i], d.values[(i + 1) % num], 3600);  // overwrite with another size
    }
    setResult(timer.nsecsElapsed(), num);

    QCOMPARE(smhash.count(), (uint)num);
    for (int i = 0; i < num; i++) {
        QCOMPARE(smhash.get(d.keys[i]), d.values[(i + 1) % num]);
    }
    smhash.clear();
}


void TestSharedMemoryHash::benchRemoveInsert_data() { benchRows(); }
void TestSharedMemoryHash::benchRemoveInsert()
{
    QFETCH(int, num);
    const auto &d = benchData(num);
    TSharedMemoryKvs smhash;
    QVERIFY(fillKvs(smhash, d));

    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < num; i += 2) {
        smhash.remove(d.keys[i]);
        smhash.set(d.missKeys[i], d.values[i], 3600);
    }
    setResult(timer.nsecsElapsed(), num);  // num/2 removes + num/2 inserts

    QCOMPARE(smhash.count(), (uint)num);
    for (int i = 0; i < num; i++) {
        if (i % 2 == 0) {
            QCOMPARE(smhash.get(d.keys[i]), QByteArray());
            QCOMPARE(smhash.get(d.missKeys[i]), d.values[i]);
        } else {
            QCOMPARE(smhash.get(d.keys[i]), d.values[i]);
        }
    }
    smhash.clear();
}


void TestSharedMemoryHash::benchGetParallel_data()
{
    QTest::addColumn<int>("num");
    QTest::addColumn<int>("procs");
    QTest::newRow("100k-1proc") << 100000 << 1;
    QTest::newRow("100k-2procs") << 100000 << 2;
    QTest::newRow("100k-4procs") << 100000 << 4;
    QTest::newRow("100k-8procs") << 100000 << 8;
}


void TestSharedMemoryHash::benchGetParallel()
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
    TSharedMemoryKvs smhash;
    QVERIFY(fillKvs(smhash, d));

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
    smhash.clear();
#endif
}

void TestSharedMemoryHash::testRehashOutOfMemory()
{
    //
    // When the memory for a new hash table cannot be allocated in rehash,
    // the KVS must keep working with the current table.
    //
    TSharedMemoryKvs smhash;
    smhash.clear();

    const uint tableSize = smhash.tableSize();
    auto key = [](int i) { return QByteArray("key") + QByteArray::number(i); };

    // Inserts items until the next insertion causes rehash
    int num = 0;
    while ((smhash.count() + 1) / (float)tableSize <= 0.8f) {
        QVERIFY(smhash.set(key(num++), "v", 100));
    }
    QCOMPARE(smhash.tableSize(), tableSize);

    // Fills up the memory by overwriting values of the first items,
    // which does not change the number of items
    constexpr int NUM_FILLERS = 300;
    QVERIFY(num > NUM_FILLERS);
    int filler = 0;
    for (int size = 4 * 1024 * 1024; size >= 8 * 1024 && filler < NUM_FILLERS; size /= 2) {
        const QByteArray value(size, 'x');
        while (filler < NUM_FILLERS && smhash.set(key(filler), value, 100)) {
            filler++;
        }
    }
    QVERIFY2(filler < NUM_FILLERS, "memory not filled up");
    QCOMPARE(smhash.count(), (uint)num);

    // This insertion causes rehash, but no memory for a new table
    bool ok = smhash.set("trigger", "v", 100);
    QCOMPARE(smhash.count(), (uint)num + (ok ? 1 : 0));

    // Checks that all items are still accessible
    for (int i = 0; i < num; i++) {
        auto val = smhash.get(key(i));
        if (i < filler) {
            QVERIFY(val.size() >= 8 * 1024);
        } else {
            QCOMPARE(val, QByteArray("v"));
        }
    }
    if (ok) {
        QCOMPARE(smhash.get("trigger"), QByteArray("v"));
    }

    smhash.clear();
    QCOMPARE(smhash.count(), 0U);
    QVERIFY(smhash.set("after", "v", 100));  // memory is available again
    QCOMPARE(smhash.get("after"), QByteArray("v"));
    smhash.clear();
}

TF_TEST_MAIN(TestSharedMemoryHash)
#include "sharedmemoryhash.moc"

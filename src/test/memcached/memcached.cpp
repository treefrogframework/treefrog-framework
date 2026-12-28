#include <TfTest/TfTest>
#include <TMemcached>
#include <TMemcachedDriver>
#include <QDateTime>
#include <QElapsedTimer>
#include <atomic>
#include <memory>
#include <vector>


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


static QByteArray uniqueKey()
{
    return "tftest:" + QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}


static QByteArray allBytes()
{
    QByteArray ret;
    for (int i = 0; i < 256; ++i) {
        ret += (char)i;
    }
    return ret;
}


static void closeConnection()
{
    auto &db = Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::Memcached);
    if (db) {
        db->close();
    }
    Tf::currentDatabaseContext()->release();
}


class TestMemcached : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase() {}
    void cleanup();
    void setGet_data();
    void setGet();
    void setGetNumber_data();
    void setGetNumber();
    void getTimeout_data();
    void getTimeout();
    void addGet_data();
    void addGet();
    void addGetNumber_data();
    void addGetNumber();
    void replaceGet_data();
    void replaceGet();
    void replaceGetNumber_data();
    void replaceGetNumber();
    void appendGet_data();
    void appendGet();
    void prependGet_data();
    void prependGet();
    void remove_data();
    void remove();
    void incr_data();
    void incr();
    void decr_data();
    void decr();
    void version();
    void keyError_data();
    void keyError();

    void isOpen();
    void binaryValue_data();
    void binaryValue();
    void largeValue_data();
    void largeValue();
    void tooLargeValue();
    void keyLength();
    void invalidKey_data();
    void invalidKey();
    void overwrite();
    void addExisting();
    void storeMissing();
    void removeMissing();
    void neverExpire();
    void negativeExpire();
    void getNumberError_data();
    void getNumberError();
    void numberLimits_data();
    void numberLimits();
    void incrNotNumber();
    void incrWithoutOk();
    void incrUnsigned();
    void incrOverflow();
    void decrLength();
    void flushAll();
    void reconnect();
    void connectToUnknownHost();
    void concurrentAccess();
    void useInAnotherThread();
};


void TestMemcached::initTestCase()
{
}


void TestMemcached::cleanup()
{
    // Returns the connection to the pool. The one used in a failed test is
    // closed, because unread replies may be left in it.
    if (QTest::currentTestFailed()) {
        closeConnection();
    }
    Tf::currentDatabaseContext()->release();
}


void TestMemcached::setGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");
    QTest::addColumn<int>("sleep_msecs");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.")
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(1, UINT_MAX)
                       << (int)Tf::random(100, 1500);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは")
                       << (int)Tf::random(2, 3)
                       << (uint)Tf::random(1, UINT_MAX)
                       << (int)Tf::random(100, 500);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ")
                       << (int)Tf::random(5, 7)
                       << (uint)Tf::random(1, UINT_MAX)
                       << (int)Tf::random(2000, 3500);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256)
                       << (int)Tf::random(5, 7)
                       << (uint)Tf::random(1, UINT_MAX)
                       << (int)Tf::random(50, 3000);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512)
                       << (int)Tf::random(3, 4)
                       << (uint)Tf::random(1, UINT_MAX)
                       << (int)Tf::random(50, 1500);
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024)
                       << (int)Tf::random(3, 4)
                       << (uint)Tf::random(1, UINT_MAX)
                       << (int)Tf::random(50, 1500);
}


void TestMemcached::setGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);
    QFETCH(int, secs);
    QFETCH(uint, flags);
    QFETCH(int, sleep_msecs);

    TMemcached memcached;
    uint flg;
    QByteArray res = memcached.get(key);
    QCOMPARE(res, QByteArray());  // empty
    bool ok = memcached.set(key, value, secs, flags);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(sleep_msecs);  // sleep
    res = memcached.get(key, &flg);  // get value
    QCOMPARE(res, value);
    QCOMPARE(flg, flags);
}


void TestMemcached::setGetNumber_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<int64_t>("value");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");
    QTest::addColumn<int>("sleep_msecs");

    QTest::newRow("1") << QUuid::createUuid().toByteArray()
                       << (int64_t)123456789
                       << (int)Tf::random(3, 5)
                       << (uint)Tf::random(0, UINT_MAX)
                       << (int)Tf::random(50, 1500);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << (int64_t)-987654321
                       << (int)Tf::random(2, 3)
                       << (uint)Tf::random(0, UINT_MAX)
                       << (int)Tf::random(200, 500);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << (int64_t)0
                       << (int)Tf::random(5, 7)
                       << (uint)Tf::random(0, UINT_MAX)
                       << (int)Tf::random(3000, 3500);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << (int64_t)Tf::random(1, INT64_MAX)
                       << (int)Tf::random(2, 3)
                       << (uint)Tf::random(0, UINT_MAX)
                       << (int)Tf::random(200, 500);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << (int64_t)-Tf::random(1, INT_MAX)
                       << (int)Tf::random(3, 4)
                       << (uint)Tf::random(0, UINT_MAX)
                       << (int)Tf::random(1000, 1500);
}


void TestMemcached::setGetNumber()
{
    QFETCH(QByteArray, key);
    QFETCH(int64_t, value);
    QFETCH(int, secs);
    QFETCH(uint, flags);
    QFETCH(int, sleep_msecs);

    TMemcached memcached;
    bool ok;
    uint flg;
    auto res = memcached.getNumber(key, &ok);
    QCOMPARE(res, 0);
    QCOMPARE(ok, false);  // failire
    ok = memcached.set(key, value, secs, flags);
    //qDebug() << "set key:" << key << "value:" << value;
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(sleep_msecs);  // sleep
    res = memcached.getNumber(key, &ok, &flg);  // get value
    //qDebug() << "got key:" << key << "value:" << res;
    QCOMPARE(res, value);
    QCOMPARE(ok, true);  // success
    QCOMPARE(flg, flags);
}


void TestMemcached::getTimeout_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");

    QTest::newRow("1") << QUuid::createUuid().toByteArray()
                       << (int)Tf::random(1, 5)
                       << (uint)Tf::random(0, UINT_MAX);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << (int)Tf::random(5, 10)
                       << (uint)Tf::random(0, UINT_MAX);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << (int)Tf::random(8, 10)
                       << (uint)Tf::random(0, UINT_MAX);
}


void TestMemcached::getTimeout()
{
    QFETCH(QByteArray, key);
    QFETCH(int, secs);
    QFETCH(uint, flags);

    TMemcached memcached;
    uint flg;
    memcached.set(key, randomString(128), secs, flags);

    Tf::msleep(secs * 1100);
    auto res = memcached.get(key, &flg);  // get value
    QCOMPARE(res, QByteArray());  // timed out
}


void TestMemcached::addGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.")
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(0, UINT_MAX);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは")
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(0, UINT_MAX);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ")
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(0, UINT_MAX);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256)
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(0, UINT_MAX);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512)
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(0, UINT_MAX);
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024)
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(0, UINT_MAX);
}


void TestMemcached::addGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);
    QFETCH(int, secs);
    QFETCH(uint, flags);

    TMemcached memcached;
    uint flg;
    QByteArray res = memcached.get(key);
    QCOMPARE(res, QByteArray());  // empty
    bool ok = memcached.add(key, value, secs, flags);
    QCOMPARE(ok, true);  // add ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = memcached.get(key, &flg);  // get value
    QCOMPARE(res, value);
    QCOMPARE(flg, flags);
}


void TestMemcached::addGetNumber_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<int64_t>("value");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");

    QTest::newRow("1") << QUuid::createUuid().toByteArray()
                       << (int64_t)123456789
                       << 10
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << (int64_t)-987654321
                       << 20
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << (int64_t)0
                       << 20
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << (int64_t)Tf::random(1, INT64_MAX)
                       << 10
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << (int64_t)-Tf::random(1, INT_MAX)
                       << 20
                       << (uint)Tf::random(1, UINT_MAX);
}


void TestMemcached::addGetNumber()
{
    QFETCH(QByteArray, key);
    QFETCH(int64_t, value);
    QFETCH(int, secs);
    QFETCH(uint, flags);

    TMemcached memcached;
    bool ok;
    uint flg;
    auto res = memcached.getNumber(key, &ok);
    QCOMPARE(res, 0);
    QCOMPARE(ok, false);  // failire
    ok = memcached.add(key, value, secs, flags);
    qDebug() << "add key:" << key << "value:" << value;
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = memcached.getNumber(key, &ok, &flg);  // get value
    qDebug() << "got key:" << key << "value:" << res;
    QCOMPARE(res, value);
    QCOMPARE(ok, true);  // success
    QCOMPARE(flg, flags);
}


void TestMemcached::replaceGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.")
                       << 10
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは")
                       << 20
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ")
                       << 30
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256)
                       << 10
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512)
                       << 20
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024)
                       << 30
                       << (uint)Tf::random(1, UINT_MAX);
}


void TestMemcached::replaceGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);
    QFETCH(int, secs);
    QFETCH(uint, flags);

    TMemcached memcached;
    uint flg;
    memcached.set(key, randomString(50), secs * Tf::random(1, 10), 23);
    Tf::msleep(Tf::random(50, 1000));  // sleep

    bool ok = memcached.replace(key, value, secs, flags);
    QCOMPARE(ok, true);  // add ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    auto res = memcached.get(key, &flg);  // get value
    QCOMPARE(res, value);
    QCOMPARE(flg, flags);
}


void TestMemcached::replaceGetNumber_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<int64_t>("value");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");

    QTest::newRow("1") << QUuid::createUuid().toByteArray()
                       << (int64_t)123456789
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << (int64_t)-987654321
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << (int64_t)0
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << (int64_t)Tf::random(1, INT64_MAX)
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << (int64_t)-Tf::random(1, INT_MAX)
                       << (int)Tf::random(3, 10)
                       << (uint)Tf::random(1, UINT_MAX);
}


void TestMemcached::replaceGetNumber()
{
    QFETCH(QByteArray, key);
    QFETCH(int64_t, value);
    QFETCH(int, secs);
    QFETCH(uint, flags);

    TMemcached memcached;
    uint flg;
    memcached.set(key, Tf::random(1, INT_MAX), secs * Tf::random(1, 10), flags);
    Tf::msleep(Tf::random(50, 1000));  // sleep

    bool ok = memcached.replace(key, value, secs, flags);
    QCOMPARE(ok, true);  // add ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    auto res = memcached.getNumber(key, &ok, &flg);  // get value
    QCOMPARE(res, value);
    QCOMPARE(ok, true);  // success
    QCOMPARE(flg, flags);
}


void TestMemcached::appendGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value1");
    QTest::addColumn<QByteArray>("value2");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.")
                       << QByteArray("こんにちは")
                       << 10
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ")
                       << QByteArray("\t\r\n")
                       << 20
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << randomString(126)
                       << randomString(256)
                       << 30
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(512)
                       << randomString(512)
                       << 10
                       << (uint)Tf::random(1, UINT_MAX);
}


void TestMemcached::appendGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value1);
    QFETCH(QByteArray, value2);
    QFETCH(int, secs);
    QFETCH(uint, flags);

    TMemcached memcached;
    uint flg;
    memcached.set(key, value1, secs, flags);
    Tf::msleep(Tf::random(50, 500));  // sleep

    bool ok = memcached.append(key, value2, secs, 11);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    auto res = memcached.get(key, &flg);  // get value
    QCOMPARE(res, value1 + value2);
    QCOMPARE(flg, flags);
}


void TestMemcached::prependGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value1");
    QTest::addColumn<QByteArray>("value2");
    QTest::addColumn<int>("secs");
    QTest::addColumn<uint>("flags");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.")
                       << QByteArray("こんにちは")
                       << 10
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ")
                       << QByteArray("\t\r\n")
                       << 20
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << randomString(126)
                       << randomString(256)
                       << 30
                       << (uint)Tf::random(1, UINT_MAX);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(512)
                       << randomString(512)
                       << 10
                       << (uint)Tf::random(1, UINT_MAX);
}


void TestMemcached::prependGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value1);
    QFETCH(QByteArray, value2);
    QFETCH(int, secs);
    QFETCH(uint, flags);

    TMemcached memcached;
    uint flg;
    memcached.set(key, value1, secs, flags);
    Tf::msleep(Tf::random(50, 500));  // sleep

    bool ok = memcached.prepend(key, value2, secs, 11);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    auto res = memcached.get(key, &flg);  // get value
    QCOMPARE(res, value2 + value1);
    QCOMPARE(flg, flags);
}


void TestMemcached::remove_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");
    QTest::addColumn<int>("secs");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.")
                       << (int)Tf::random(5, 3600);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ")
                       << (int)Tf::random(5, 3600);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << randomString(256)
                       << (int)Tf::random(5, 3600);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(512)
                       << (int)Tf::random(5, 3600);
}


void TestMemcached::remove()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);
    QFETCH(int, secs);

    TMemcached memcached;
    memcached.set(key, value, secs);
    Tf::msleep(Tf::random(50, 500));  // sleep

    bool ok = memcached.remove(key);
    QCOMPARE(ok, true);  // set ok
    auto res = memcached.get(key);  // get value
    QCOMPARE(res, QByteArray());
}


void TestMemcached::incr_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<uint64_t>("value");
    QTest::addColumn<uint64_t>("incr");
    QTest::addColumn<int>("secs");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << (uint64_t)0 << (uint64_t)0
                       << (int)Tf::random(5, 3600);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << (uint64_t)0 << (uint64_t)Tf::random(1, INT64_MAX)
                       << (int)Tf::random(5, 3600);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << (uint64_t)Tf::random(1, INT64_MAX) << (uint64_t)0
                       << (int)Tf::random(5, 3600);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << (uint64_t)Tf::random(0, INT64_MAX / 2) << (uint64_t)Tf::random(0, INT64_MAX / 2)
                       << (int)Tf::random(5, 3600);
}


void TestMemcached::incr()
{
    QFETCH(QByteArray, key);
    QFETCH(uint64_t, value);
    QFETCH(uint64_t, incr);
    QFETCH(int, secs);

    TMemcached memcached;
    bool ok;
    memcached.set(key, value, secs);
    Tf::msleep(Tf::random(50, 500));  // sleep
    uint64_t res = memcached.incr(key + "hoge", incr, &ok);
    QCOMPARE(res, 0UL);
    QCOMPARE(ok, false);  // incr failure

    res = memcached.incr(key, incr, &ok);
    QCOMPARE(ok, true);  // incr ok
    QCOMPARE(res, value + incr);

    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = memcached.getNumber(key, &ok);  // get value
    QCOMPARE(ok, true);  // get ok
    QCOMPARE(res, value + incr);
}


void TestMemcached::decr_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<uint64_t>("value");
    QTest::addColumn<uint64_t>("decr");
    QTest::addColumn<int>("secs");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << (uint64_t)0 << (uint64_t)0
                       << (int)Tf::random(5, 3600);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << (uint64_t)0 << (uint64_t)Tf::random(1, INT64_MAX)
                       << (int)Tf::random(5, 3600);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << (uint64_t)Tf::random(1, INT64_MAX) << (uint64_t)0
                       << (int)Tf::random(5, 3600);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << (uint64_t)Tf::random(INT64_MAX / 2, INT64_MAX) << (uint64_t)Tf::random(0, INT64_MAX / 2)
                       << (int)Tf::random(5, 3600);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << (uint64_t)Tf::random(0, INT64_MAX / 2) << (uint64_t)Tf::random(INT64_MAX / 2, INT64_MAX)
                       << (int)Tf::random(5, 3600);
}


void TestMemcached::decr()
{
    QFETCH(QByteArray, key);
    QFETCH(uint64_t, value);
    QFETCH(uint64_t, decr);
    QFETCH(int, secs);

    TMemcached memcached;
    bool ok;
    memcached.set(key, value, secs);
    Tf::msleep(Tf::random(50, 500));  // sleep
    uint64_t res = memcached.decr(key + "foo", decr, &ok);
    QCOMPARE(res, 0UL);
    QCOMPARE(ok, false);  // decr failure

    res = memcached.decr(key, decr, &ok);
    QCOMPARE(ok, true);  // decr ok
    if (value > decr) {
        QCOMPARE(res, value - decr);
    } else {
        QCOMPARE(res, 0UL);
    }

    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = memcached.getNumber(key, &ok);  // get value
    QCOMPARE(ok, true);  // get ok
    if (value > decr) {
        QCOMPARE(res, value - decr);
    } else {
        QCOMPARE(res, 0UL);
    }
}


void TestMemcached::version()
{
    TMemcached memcached;
    auto version = memcached.version();
    qDebug() << version;
    QVERIFY(!version.isEmpty());
}


void TestMemcached::keyError_data()
{
    // Invalid keys
    QTest::addColumn<QByteArray>("key");

    QTest::newRow("1") << QByteArray("");
    QTest::newRow("2") << QByteArray(" ");
    QTest::newRow("3") << QByteArray("\t");
    QTest::newRow("4") << QByteArray("\n");
    QTest::newRow("5") << QByteArray("\r\n");
    QTest::newRow("6") << QByteArray(" bad");
    QTest::newRow("7") << QByteArray("bad key");
    QTest::newRow("8") << QByteArray("hoge ");
    QTest::newRow("9") << QByteArray("foo\n");
}


void TestMemcached::keyError()
{
    QFETCH(QByteArray, key);

    TMemcached memcached;
    bool ok = memcached.set(key, randomString(256), Tf::random(50, 500));
    QCOMPARE(ok, false);  // key failure
    ok = memcached.set(key, 1, Tf::random(50, 500));
    QCOMPARE(ok, false);  // key failure
    ok = memcached.add(key, randomString(256), Tf::random(50, 500));
    QCOMPARE(ok, false);  // key failure
    ok = memcached.add(key, 2, Tf::random(50, 500));
    QCOMPARE(ok, false);  // key failure
}


void TestMemcached::isOpen()
{
    TMemcached memcached;
    QVERIFY(memcached.isOpen());
}


void TestMemcached::binaryValue_data()
{
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("empty") << QByteArray("");
    QTest::newRow("null char") << QByteArray("\0", 1);
    QTest::newRow("all bytes") << allBytes();
    QTest::newRow("CRLF only") << QByteArray("\r\n");
    QTest::newRow("like a reply") << QByteArray("\r\nEND\r\nVALUE key 0 3\r\nabc\r\nEND\r\n");
}


void TestMemcached::binaryValue()
{
    QFETCH(QByteArray, value);

    TMemcached memcached;
    const QByteArray key = uniqueKey();
    uint flags = 0;
    QVERIFY(memcached.set(key, value, 60, 123));
    QCOMPARE(memcached.get(key, &flags), value);
    QCOMPARE(flags, 123U);  // exists even if the value is empty
    QVERIFY(memcached.append(key, value, 60));
    QCOMPARE(memcached.get(key), value + value);
    QVERIFY(memcached.remove(key));
}


void TestMemcached::largeValue_data()
{
    QTest::addColumn<int>("size");

    QTest::newRow("16KB") << 16 * 1024;
    QTest::newRow("64KB") << 64 * 1024;
    QTest::newRow("256KB") << 256 * 1024;
    QTest::newRow("1000KB") << 1000 * 1024;  // max item size is 1MB by default
}


void TestMemcached::largeValue()
{
    QFETCH(int, size);

    // The reply is received in several pieces
    const QByteArray key = uniqueKey();
    const QByteArray value = allBytes().repeated(size / 256);
    bool ok = true;
    for (int i = 0; i < 20 && ok; ++i) {
        TMemcached memcached;
        QVERIFY(memcached.set(key, value, 60));
        ok = (memcached.get(key) == value);  // not to print a large value
    }
    QVERIFY(TMemcached().remove(key));
    QVERIFY(ok);
}


void TestMemcached::tooLargeValue()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();
    QVERIFY(memcached.set(key, "old", 60));
    QVERIFY(!memcached.set(key, QByteArray(2 * 1024 * 1024, 'x'), 60));

    // The connection is still available
    QVERIFY(memcached.isOpen());
    QCOMPARE(memcached.get(key), QByteArray());  // the old value was removed by the server
    QVERIFY(memcached.set(key, "new", 60));
    QCOMPARE(memcached.get(key), QByteArray("new"));
    QVERIFY(memcached.remove(key));
}


void TestMemcached::keyLength()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey().leftJustified(250, 'k');  // max length

    QVERIFY(memcached.set(key, "value", 60));
    QCOMPARE(memcached.get(key), QByteArray("value"));
    QVERIFY(memcached.remove(key));
    QCOMPARE(memcached.get(key + "k"), QByteArray());  // too long
    QVERIFY(!memcached.remove(key + "k"));

    // The value must not be executed as a command
    const QByteArray other = uniqueKey();
    QVERIFY(memcached.set(other, "value", 60));
    QVERIFY(!memcached.set(key + "k", "delete " + other, 60));
    QVERIFY(!memcached.add(key + "k", "delete " + other, 60));
    QCOMPARE(memcached.get(other), QByteArray("value"));
    QVERIFY(memcached.remove(other));
}


void TestMemcached::invalidKey_data()
{
    QTest::addColumn<QByteArray>("key");

    QTest::newRow("empty") << QByteArray("");
    QTest::newRow("space") << QByteArray("bad key");
    QTest::newRow("null char") << QByteArray("bad\0key", 7);
    QTest::newRow("CRLF") << QByteArray("key\r\nflush_all");
    QTest::newRow("DEL") << QByteArray("key\x7f");
    QTest::newRow("utf8") << QByteArray("キー");
}


void TestMemcached::invalidKey()
{
    QFETCH(QByteArray, key);

    TMemcached memcached;
    const QByteArray other = uniqueKey();
    QVERIFY(memcached.set(other, "value", 60));

    bool ok = true;
    QCOMPARE(memcached.get(key), QByteArray());
    QCOMPARE(memcached.getNumber(key, &ok), 0);
    QCOMPARE(ok, false);
    QVERIFY(!memcached.set(key, "value", 60));
    QVERIFY(!memcached.add(key, "value", 60));
    QVERIFY(!memcached.replace(key, "value", 60));
    QVERIFY(!memcached.replace(key, 1, 60));
    QVERIFY(!memcached.append(key, "value", 60));
    QVERIFY(!memcached.prepend(key, "value", 60));
    QVERIFY(!memcached.remove(key));
    ok = true;
    QCOMPARE(memcached.incr(key, 1, &ok), 0UL);
    QCOMPARE(ok, false);
    ok = true;
    QCOMPARE(memcached.decr(key, 1, &ok), 0UL);
    QCOMPARE(ok, false);

    // Other items and the connection are not affected
    QCOMPARE(memcached.get(other), QByteArray("value"));
    QVERIFY(memcached.remove(other));
}


void TestMemcached::overwrite()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();
    uint flags = 0;

    QVERIFY(memcached.set(key, "a long value", 60, 1));
    QVERIFY(memcached.set(key, "short", 60, UINT_MAX));
    QCOMPARE(memcached.get(key, &flags), QByteArray("short"));
    QCOMPARE(flags, UINT_MAX);
    QVERIFY(memcached.set(key, 5, 60));
    QCOMPARE(memcached.getNumber(key, nullptr, &flags), 5);
    QCOMPARE(flags, 0U);
    QVERIFY(memcached.remove(key));
}


void TestMemcached::addExisting()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();

    QVERIFY(memcached.add(key, "first", 60, 1));
    QVERIFY(!memcached.add(key, "second", 60, 2));
    QVERIFY(!memcached.add(key, 3, 60, 3));
    uint flags = 0;
    QCOMPARE(memcached.get(key, &flags), QByteArray("first"));
    QCOMPARE(flags, 1U);
    QVERIFY(memcached.remove(key));
    QVERIFY(memcached.add(key, "second", 60));  // can be added after removal
    QVERIFY(memcached.remove(key));
}


void TestMemcached::storeMissing()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();

    QVERIFY(!memcached.replace(key, "value", 60));
    QVERIFY(!memcached.replace(key, 1, 60));
    QVERIFY(!memcached.append(key, "value", 60));
    QVERIFY(!memcached.prepend(key, "value", 60));
    QCOMPARE(memcached.get(key), QByteArray());
}


void TestMemcached::removeMissing()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();

    QVERIFY(!memcached.remove(key));
    QVERIFY(memcached.set(key, "value", 60));
    QVERIFY(memcached.remove(key));
    QVERIFY(!memcached.remove(key));
}


void TestMemcached::neverExpire()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();

    QVERIFY(memcached.set(key, "value", 0));
    Tf::msleep(1500);
    QCOMPARE(memcached.get(key), QByteArray("value"));
    QVERIFY(memcached.remove(key));
}


void TestMemcached::negativeExpire()
{
    // The item expires immediately
    TMemcached memcached;
    const QByteArray key = uniqueKey();
    const QByteArray other = uniqueKey();

    QVERIFY(memcached.set(key, "old", 60));
    QVERIFY(memcached.set(other, "value", 60));
    QVERIFY(memcached.set(key, "delete " + other, -1));
    QCOMPARE(memcached.get(key), QByteArray());
    QCOMPARE(memcached.get(other), QByteArray("value"));  // the value isn't executed as a command
    QVERIFY(memcached.add(key, 1, -1));
    QCOMPARE(memcached.get(key), QByteArray());
    QVERIFY(memcached.remove(other));
}


void TestMemcached::getNumberError_data()
{
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("empty") << QByteArray("");
    QTest::newRow("string") << QByteArray("abc");
    QTest::newRow("trailing chars") << QByteArray("12abc");
    QTest::newRow("decimal") << QByteArray("1.5");
    QTest::newRow("out of range") << QByteArray("9223372036854775808");
}


void TestMemcached::getNumberError()
{
    QFETCH(QByteArray, value);

    TMemcached memcached;
    const QByteArray key = uniqueKey();
    bool ok = true;
    QVERIFY(memcached.set(key, value, 60));
    QCOMPARE(memcached.getNumber(key, &ok), 0);
    QCOMPARE(ok, false);
    QCOMPARE(memcached.getNumber(key), 0);
    QVERIFY(memcached.remove(key));
}


void TestMemcached::numberLimits_data()
{
    QTest::addColumn<int64_t>("value");

    QTest::newRow("max") << (int64_t)INT64_MAX;
    QTest::newRow("min") << (int64_t)INT64_MIN;
    QTest::newRow("-1") << (int64_t)-1;
}


void TestMemcached::numberLimits()
{
    QFETCH(int64_t, value);

    TMemcached memcached;
    const QByteArray key = uniqueKey();
    bool ok = false;
    QVERIFY(memcached.set(key, value, 60));
    QCOMPARE(memcached.getNumber(key, &ok), value);
    QCOMPARE(ok, true);
    QVERIFY(memcached.remove(key));
}


void TestMemcached::incrNotNumber()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();
    bool ok = true;

    QVERIFY(memcached.set(key, "abc", 60));
    QCOMPARE(memcached.incr(key, 1, &ok), 0UL);
    QCOMPARE(ok, false);
    ok = true;
    QCOMPARE(memcached.decr(key, 1, &ok), 0UL);
    QCOMPARE(ok, false);
    QCOMPARE(memcached.get(key), QByteArray("abc"));
    QVERIFY(memcached.remove(key));
}


void TestMemcached::incrWithoutOk()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();

    QCOMPARE(memcached.incr(key, 1), 0UL);  // not exist
    QCOMPARE(memcached.decr(key, 1), 0UL);
    QVERIFY(memcached.set(key, 5, 60));
    QCOMPARE(memcached.incr(key, 3), 8UL);
    QCOMPARE(memcached.decr(key, 6), 2UL);
    QCOMPARE(memcached.decr(key, 6), 0UL);  // not below 0
    QVERIFY(memcached.remove(key));
}


void TestMemcached::incrUnsigned()
{
    // The counter is an unsigned 64 bit integer
    TMemcached memcached;
    const QByteArray key = uniqueKey();
    bool ok = false;

    QVERIFY(memcached.set(key, (int64_t)INT64_MAX, 60));
    uint64_t res = memcached.incr(key, 1, &ok);
    QCOMPARE(memcached.get(key), QByteArray("9223372036854775808"));  // incremented by the server
    QCOMPARE(ok, true);
    QCOMPARE(res, (uint64_t)INT64_MAX + 1);
    QCOMPARE(memcached.decr(key, 0, &ok), (uint64_t)INT64_MAX + 1);
    QCOMPARE(ok, true);
    QVERIFY(memcached.remove(key));
}


void TestMemcached::incrOverflow()
{
    TMemcached memcached;
    const QByteArray key = uniqueKey();
    bool ok = false;

    QVERIFY(memcached.set(key, QByteArray::number((qulonglong)UINT64_MAX), 60));
    QCOMPARE(memcached.incr(key, 3, &ok), 2UL);  // wraps around
    QCOMPARE(ok, true);
    QVERIFY(memcached.remove(key));
}


void TestMemcached::decrLength()
{
    // The length isn't changed by the server, spaces may follow the number
    TMemcached memcached;
    const QByteArray key = uniqueKey();
    bool ok = false;

    QVERIFY(memcached.set(key, 1000, 60));
    QCOMPARE(memcached.decr(key, 999, &ok), 1UL);
    QCOMPARE(ok, true);
    QCOMPARE(memcached.getNumber(key, &ok), 1);
    QCOMPARE(ok, true);
    QVERIFY(memcached.remove(key));
}


void TestMemcached::flushAll()
{
    TMemcached memcached;
    const QByteArray key1 = uniqueKey();
    const QByteArray key2 = uniqueKey();

    QVERIFY(memcached.set(key1, "1", 60));
    QVERIFY(memcached.set(key2, "2", 0));
    QVERIFY(memcached.flushAll());
    QCOMPARE(memcached.get(key1), QByteArray());
    QCOMPARE(memcached.get(key2), QByteArray());
    Tf::msleep(1100);  // the time resolution of the server is a second
    QVERIFY(memcached.set(key1, "3", 60));
    QCOMPARE(memcached.get(key1), QByteArray("3"));
    QVERIFY(memcached.remove(key1));
}


void TestMemcached::reconnect()
{
    const QByteArray key = uniqueKey();
    QElapsedTimer timer;
    timer.start();
    {
        TMemcached memcached;
        QVERIFY(memcached.set(key, "value", 60));

        // Closed by the server
        auto &db = Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::Memcached);
        db->command("quit\r\n");
        QCOMPARE(memcached.get(key), QByteArray());
        QVERIFY(!memcached.isOpen());
        QVERIFY(!memcached.set(key, "x", 60));
        QVERIFY(!memcached.remove(key));
        QCOMPARE(memcached.version(), QByteArray());
    }
    Tf::currentDatabaseContext()->release();

    TMemcached memcached;
    QVERIFY(memcached.isOpen());
    QCOMPARE(memcached.get(key), QByteArray("value"));
    QVERIFY(timer.elapsed() < 3000);  // no command waits for the timeout
    QVERIFY(memcached.remove(key));
}


void TestMemcached::connectToUnknownHost()
{
    // Must not connect to the server on this machine
    TMemcachedDriver driver;
    QVERIFY(!driver.open("", "", "", "unknown-host.invalid", 0, ""));
    QVERIFY(!driver.isOpen());
}


void TestMemcached::concurrentAccess()
{
    constexpr int THREADS = 8;
    constexpr int COUNT = 200;
    std::atomic<int> errors {0};
    const QByteArray counter = uniqueKey();
    {
        TMemcached memcached;
        QVERIFY(memcached.set(counter, 0, 60));
    }

    std::vector<std::unique_ptr<QThread>> threads;
    for (int i = 0; i < THREADS; ++i) {
        threads.emplace_back(QThread::create([&errors, &counter, i]() {
            TDatabaseContext context;
            TDatabaseContext::setCurrentDatabaseContext(&context);
            {
                TMemcached memcached;
                const QByteArray key = uniqueKey();
                for (int j = 0; j < COUNT; ++j) {
                    const QByteArray value = QByteArray::number(i) + ":" + QByteArray::number(j) + QByteArray(j * 5, 'x');
                    bool ok = false;
                    memcached.incr(counter, 1, &ok);
                    if (!ok || !memcached.set(key, value, 60) || memcached.get(key) != value) {
                        errors++;
                    }
                }
                memcached.remove(key);
            }
            TDatabaseContext::setCurrentDatabaseContext(nullptr);
        }));
    }
    for (auto &th : threads) {
        th->start();
    }
    for (auto &th : threads) {
        th->wait();
    }

    TMemcached memcached;
    QCOMPARE(errors.load(), 0);
    QCOMPARE(memcached.getNumber(counter), THREADS * COUNT);
    QVERIFY(memcached.remove(counter));
}


// A connection returned to the pool is used by another thread, while the event
// loop of the previous thread is running
void TestMemcached::useInAnotherThread()
{
    const QByteArray key = uniqueKey();

    for (int i = 0; i < 10; ++i) {
        {
            TMemcached memcached;
            QVERIFY(memcached.set(key, "value", 60));
        }
        Tf::currentDatabaseContext()->release();

        QByteArray value;
        std::unique_ptr<QThread> thread(QThread::create([&]() {
            TDatabaseContext context;
            TDatabaseContext::setCurrentDatabaseContext(&context);
            {
                TMemcached memcached;
                value = memcached.get(key);
            }
            TDatabaseContext::setCurrentDatabaseContext(nullptr);
        }));
        thread->start();
        thread->wait();
        QCOMPARE(value, QByteArray("value"));

        QEventLoop eventLoop;
        eventLoop.processEvents();
    }

    TMemcached memcached;
    QVERIFY(memcached.remove(key));
}


TF_TEST_MAIN(TestMemcached)
#include "memcached.moc"

#include <TfTest/TfTest>
#include <TRedis>
#include <TRedisDriver>
#include <QDateTime>
#include <QElapsedTimer>
#include <atomic>
#include <memory>
#include <vector>


static QString randomString(int length)
{
    static const QString str = QString::fromUtf8(
        u8"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+/^=_[]@:;!#$%()~? \t\n"
        "あいうえおかきくけこさしすせそたちつてとなにぬねのはひふへほまみむめもやゆよをぁぃぅぇぉっゃゅょ"
        "アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨヲァィゥェォッャュョヴ"
        "０１２３４５６７８９零一二三四五六七八九十百千万億兆京垓じょ穣溝澗正載極恒河沙阿僧祇那由他不可思議無量大数"
    );

    QString ret;
    for (int i = 0; i < length; ++i) {
        ret += str[(int)Tf::random(str.length() - 1)];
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


class TestRedis : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase() {}
    void cleanup();
    void exists_data();
    void exists();
    void setGet_data();
    void setGet();
    void setexGet_data();
    void setexGet();
    void setnxGet_data();
    void setnxGet();
    void getSet_data();
    void getSet();

    void setsGet_data();
    void setsGet();
    void setsexGet_data();
    void setsexGet();
    void setsnxGet_data();
    void setsnxGet();
    void getSets_data();
    void getSets();

    void isOpen();
    void binaryValue_data();
    void binaryValue();
    void binaryKey_data();
    void binaryKey();
    void overwrite();
    void expire();
    void invalidExpire_data();
    void invalidExpire();
    void del();
    void delKeys();
    void pushList();
    void pushStringList();
    void lrange_data();
    void lrange();
    void lrangeEmpty();
    void lrangeEmptyElement();
    void lindex_data();
    void lindex();
    void largeList();
    void hash();
    void hashString();
    void hashDel();
    void hashGetAll();
    void hashGetAllEmpty();
    void hashGetAllEmptyValue();
    void wrongType();
    void commandError();
    void flushDb();
    void reconnect();
    void connectToUnknownHost();
    void concurrentAccess();
    void useInAnotherThread();
};


void TestRedis::initTestCase()
{
}


void TestRedis::cleanup()
{
    // Returns the connection to the pool, so that a connection closed by
    // a failed test isn't used in the next one
    Tf::currentDatabaseContext()->release();
}


void TestRedis::exists_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは");
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ");
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256).toLatin1();
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512).toLatin1();
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024).toLatin1();
}


void TestRedis::exists()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TRedis redis;
    bool exists = redis.exists(key);
    QCOMPARE(exists, false);  // not exist

    bool ok = redis.set(key, value);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1000));  // sleep
    exists = redis.exists(key);
    QCOMPARE(exists, true);
}


void TestRedis::setGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは");
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ");
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256).toLatin1();
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512).toLatin1();
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024).toLatin1();
}


void TestRedis::setGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TRedis redis;
    auto res = redis.get(key);
    QCOMPARE(res, QByteArray());  // empty
    bool ok = redis.set(key, value);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = redis.get(key);  // get value
    QCOMPARE(res, value);
}


void TestRedis::setexGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");
    QTest::addColumn<int>("secs");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.")
                       << (int)Tf::random(2, 10);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは")
                       << (int)Tf::random(2, 10);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ")
                       << (int)Tf::random(2, 10);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256).toLatin1()
                       << (int)Tf::random(2, 10);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512).toLatin1()
                       << (int)Tf::random(2, 10);
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024).toLatin1()
                       << (int)Tf::random(2, 10);
}


void TestRedis::setexGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);
    QFETCH(int, secs);

    TRedis redis;
    auto res = redis.get(key);
    QCOMPARE(res, QByteArray());  // empty
    bool ok = redis.setEx(key, value, secs);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1700));  // sleep
    res = redis.get(key);  // get value
    QCOMPARE(res, value);
}


void TestRedis::setnxGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは");
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ");
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256).toLatin1();
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512).toLatin1();
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024).toLatin1();
}


void TestRedis::setnxGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TRedis redis;
    auto res = redis.get(key);
    QCOMPARE(res, QByteArray());  // empty
    bool ok = redis.setNx(key, value);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = redis.get(key);  // get value
    QCOMPARE(res, value);

    Tf::msleep(Tf::random(50, 100));  // sleep
    ok = redis.setNx(key, "value");
    QCOMPARE(ok, false);  // set failure
    res = redis.get(key);  // get value
    QCOMPARE(res, value);
}


void TestRedis::getSet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QByteArray("Hello world.");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QByteArray("こんにちは");
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QByteArray(" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ");
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256).toLatin1();
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512).toLatin1();
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024).toLatin1();
}


void TestRedis::getSet()
{
    QFETCH(QByteArray, key);
    QFETCH(QByteArray, value);

    TRedis redis;
    QByteArray res = redis.getSet(key, value);
    QCOMPARE(res, QByteArray());
    Tf::msleep(Tf::random(50, 200));  // sleep

    res = redis.getSet(key, value + value);
    QCOMPARE(res, value);
    Tf::msleep(Tf::random(50, 500));  // sleep
    res = redis.get(key);
    QCOMPARE(res, value + value);
}

///---------------------------------------------------

void TestRedis::setsGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QString>("value");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QString(u8"Hello world.");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QString(u8"こんにちは");
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QString(u8" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ");
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512);
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024);
}


void TestRedis::setsGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QString, value);

    TRedis redis;
    auto res = redis.gets(key);
    QCOMPARE(res, QByteArray());  // empty
    bool ok = redis.sets(key, value);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = redis.gets(key);  // get value
    QCOMPARE(res, value);
}


void TestRedis::setsexGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QString>("value");
    QTest::addColumn<int>("secs");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QString(u8"Hello world.")
                       << (int)Tf::random(2, 10);
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QString(u8"こんにちは")
                       << (int)Tf::random(2, 10);
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QString(u8" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ")
                       << (int)Tf::random(2, 10);
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256)
                       << (int)Tf::random(2, 10);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512)
                       << (int)Tf::random(2, 10);
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024)
                       << (int)Tf::random(2, 10);
}


void TestRedis::setsexGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QString, value);
    QFETCH(int, secs);

    TRedis redis;
    auto res = redis.gets(key);
    QCOMPARE(res, QByteArray());  // empty
    bool ok = redis.setsEx(key, value, secs);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = redis.gets(key);  // get value
    QCOMPARE(res, value);
}


void TestRedis::setsnxGet_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QString>("value");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QString(u8"Hello world.");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QString(u8"こんにちは");
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QString(u8" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ");
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512);
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024);
}


void TestRedis::setsnxGet()
{
    QFETCH(QByteArray, key);
    QFETCH(QString, value);

    TRedis redis;
    auto res = redis.gets(key);
    QCOMPARE(res, QByteArray());  // empty
    bool ok = redis.setsNx(key, value);
    QCOMPARE(ok, true);  // set ok
    Tf::msleep(Tf::random(50, 1900));  // sleep
    res = redis.gets(key);  // get value
    QCOMPARE(res, value);

    Tf::msleep(Tf::random(50, 100));  // sleep
    ok = redis.setsNx(key, "value");
    QCOMPARE(ok, false);  // set failure
    res = redis.gets(key);  // get value
    QCOMPARE(res, value);
}


void TestRedis::getSets_data()
{
    QTest::addColumn<QByteArray>("key");
    QTest::addColumn<QString>("value");

    QTest::newRow("1") << QByteArray::number(QDateTime::currentSecsSinceEpoch())
                       << QString(u8"Hello world.");
    QTest::newRow("2") << QUuid::createUuid().toByteArray()
                       << QString(u8"こんにちは");
    QTest::newRow("3") << QUuid::createUuid().toByteArray()
                       << QString(u8" Hello world. \r\nこんにちは、\n\"世界\"\t!!! ");
    QTest::newRow("4") << QUuid::createUuid().toByteArray()
                       << randomString(256);
    QTest::newRow("5") << QUuid::createUuid().toByteArray()
                       << randomString(512);
    QTest::newRow("6") << QUuid::createUuid().toByteArray()
                       << randomString(1024);
}


void TestRedis::getSets()
{
    QFETCH(QByteArray, key);
    QFETCH(QString, value);

    TRedis redis;
    auto res = redis.getsSets(key, value);
    QCOMPARE(res, QString());  // empty
    Tf::msleep(Tf::random(50, 200));  // sleep

    res = redis.getsSets(key, value + value);
    QCOMPARE(res, value);
    Tf::msleep(Tf::random(50, 500));  // sleep
    res = redis.gets(key);
    QCOMPARE(res, value + value);
}


///---------------------------------------------------

void TestRedis::isOpen()
{
    TRedis redis;
    QVERIFY(redis.isOpen());
}


void TestRedis::binaryValue_data()
{
    QTest::addColumn<QByteArray>("value");

    QTest::newRow("empty") << QByteArray("");
    QTest::newRow("null char") << QByteArray("\0", 1);
    QTest::newRow("all bytes") << allBytes();
    QTest::newRow("CRLF only") << QByteArray("\r\n");
    QTest::newRow("like a reply") << QByteArray("$-1\r\n*0\r\n-ERR\r\n");
    QTest::newRow("64KB") << allBytes().repeated(256);
    QTest::newRow("1MB") << allBytes().repeated(4 * 1024);
    QTest::newRow("8MB") << allBytes().repeated(32 * 1024);
}


void TestRedis::binaryValue()
{
    QFETCH(QByteArray, value);

    TRedis redis;
    const QByteArray key = uniqueKey();
    QVERIFY(redis.setEx(key, value, 60));
    QVERIFY(redis.exists(key));
    QVERIFY(redis.get(key) == value);  // not to print a large value
    QVERIFY(redis.getSet(key, "next") == value);
    QCOMPARE(redis.get(key), QByteArray("next"));
    QVERIFY(redis.del(key));
}


void TestRedis::binaryKey_data()
{
    QTest::addColumn<QByteArray>("suffix");

    QTest::newRow("space") << QByteArray(" a b ");
    QTest::newRow("CRLF") << QByteArray("\r\nGET x\r\n");
    QTest::newRow("utf8") << QByteArray("キー");
    QTest::newRow("all bytes") << allBytes();
    QTest::newRow("64KB") << QByteArray(64 * 1024, 'k');
}


void TestRedis::binaryKey()
{
    QFETCH(QByteArray, suffix);

    TRedis redis;
    const QByteArray key = uniqueKey() + suffix;
    QVERIFY(!redis.exists(key));
    QVERIFY(redis.setEx(key, "value", 60));
    QVERIFY(redis.exists(key));
    QCOMPARE(redis.get(key), QByteArray("value"));
    QVERIFY(redis.del(key));
    QVERIFY(!redis.exists(key));
}


void TestRedis::overwrite()
{
    TRedis redis;
    const QByteArray key = uniqueKey();

    QVERIFY(redis.set(key, "1"));
    QVERIFY(redis.set(key, "2"));
    QCOMPARE(redis.get(key), QByteArray("2"));

    // Overwritten regardless of its type
    QVERIFY(redis.del(key));
    QCOMPARE(redis.rpush(key, {"a", "b"}), 2);
    QVERIFY(redis.set(key, "3"));
    QCOMPARE(redis.get(key), QByteArray("3"));
    QVERIFY(redis.del(key));
}


void TestRedis::expire()
{
    TRedis redis;
    const QByteArray key1 = uniqueKey();
    const QByteArray key2 = uniqueKey();

    QVERIFY(redis.setEx(key1, "value", 1));
    QVERIFY(redis.setsEx(key2, "value", 1));
    QVERIFY(redis.exists(key1));
    QVERIFY(redis.exists(key2));
    Tf::msleep(1500);
    QVERIFY(!redis.exists(key1));
    QVERIFY(!redis.exists(key2));
    QCOMPARE(redis.get(key1), QByteArray());
    QVERIFY(redis.setNx(key1, "new"));  // can be set after expiration

    // SET removes the timeout
    QVERIFY(redis.setEx(key1, "value", 1));
    QVERIFY(redis.set(key1, "forever"));
    Tf::msleep(1500);
    QCOMPARE(redis.get(key1), QByteArray("forever"));
    QVERIFY(redis.del(key1));
}


void TestRedis::invalidExpire_data()
{
    QTest::addColumn<int>("secs");

    QTest::newRow("zero") << 0;
    QTest::newRow("negative") << -1;
}


void TestRedis::invalidExpire()
{
    QFETCH(int, secs);

    TRedis redis;
    const QByteArray key = uniqueKey();
    QVERIFY(!redis.setEx(key, "value", secs));
    QVERIFY(redis.isOpen());
    QVERIFY(!redis.exists(key));
}


void TestRedis::del()
{
    TRedis redis;
    const QByteArray key = uniqueKey();

    QVERIFY(!redis.del(key));  // not exist
    QVERIFY(redis.set(key, "value"));
    QVERIFY(redis.del(key));
    QVERIFY(!redis.exists(key));
    QCOMPARE(redis.get(key), QByteArray());
    QVERIFY(!redis.del(key));  // already deleted
}


void TestRedis::delKeys()
{
    TRedis redis;
    const QByteArrayList keys = {uniqueKey(), uniqueKey(), uniqueKey()};

    QVERIFY(redis.set(keys[0], "0"));
    QVERIFY(redis.set(keys[2], "2"));
    QCOMPARE(redis.del(keys), 2);  // keys[1] is ignored
    QCOMPARE(redis.del(keys), 0);

    QCOMPARE(redis.del(QByteArrayList()), 0);  // error response
    QVERIFY(redis.isOpen());
}


void TestRedis::pushList()
{
    TRedis redis;
    const QByteArray key = uniqueKey();

    QCOMPARE(redis.llen(key), 0);  // not exist
    QCOMPARE(redis.rpush(key, {"c"}), 1);
    QCOMPARE(redis.rpush(key, {"d", "e"}), 3);
    QCOMPARE(redis.lpush(key, {"b", "a"}), 5);  // inserted one after the other
    QCOMPARE(redis.llen(key), 5);
    QCOMPARE(redis.lrange(key, 0, -1), QByteArrayList({"a", "b", "c", "d", "e"}));

    // Binary elements
    QCOMPARE(redis.rpush(key, {"$-1\r\n", allBytes(), "\r\n"}), 8);
    QCOMPARE(redis.lrange(key, 5, 7), QByteArrayList({"$-1\r\n", allBytes(), "\r\n"}));

    QCOMPARE(redis.rpush(key, {}), 0);  // error response
    QVERIFY(redis.isOpen());
    QCOMPARE(redis.llen(key), 8);
    QVERIFY(redis.del(key));
}


void TestRedis::pushStringList()
{
    TRedis redis;
    const QByteArray key = uniqueKey();
    const QStringList values = {QString::fromUtf8("こんにちは"), "abc", QString::fromUtf8("😀 \r\n")};

    QCOMPARE(redis.rpushs(key, values), 3);
    QCOMPARE(redis.lranges(key, 0, -1), values);
    QCOMPARE(redis.lpushs(key, {QString::fromUtf8("世界")}), 4);
    QCOMPARE(redis.lindexs(key, 0), QString::fromUtf8("世界"));
    QCOMPARE(redis.lindexs(key, -1), values[2]);
    QVERIFY(redis.del(key));
}


void TestRedis::lrange_data()
{
    QTest::addColumn<int>("start");
    QTest::addColumn<int>("end");
    QTest::addColumn<QByteArrayList>("expected");

    QTest::newRow("all") << 0 << -1 << QByteArrayList({"a", "b", "c", "d"});
    QTest::newRow("first") << 0 << 0 << QByteArrayList({"a"});
    QTest::newRow("middle") << 1 << 2 << QByteArrayList({"b", "c"});
    QTest::newRow("last two") << -2 << -1 << QByteArrayList({"c", "d"});
    QTest::newRow("beyond the end") << 2 << 100 << QByteArrayList({"c", "d"});
    QTest::newRow("before the start") << -100 << 1 << QByteArrayList({"a", "b"});
}


void TestRedis::lrange()
{
    QFETCH(int, start);
    QFETCH(int, end);
    QFETCH(QByteArrayList, expected);

    TRedis redis;
    const QByteArray key = uniqueKey();
    QCOMPARE(redis.rpush(key, {"a", "b", "c", "d"}), 4);
    QCOMPARE(redis.lrange(key, start, end), expected);
    QVERIFY(redis.del(key));
}


void TestRedis::lrangeEmpty()
{
    TRedis redis;
    QElapsedTimer timer;
    timer.start();
    QCOMPARE(redis.lrange(uniqueKey(), 0, -1), QByteArrayList());  // not exist
    QVERIFY(redis.isOpen());
    QVERIFY(timer.elapsed() < 2000);  // not timed out
}


void TestRedis::lrangeEmptyElement()
{
    const QByteArray key = uniqueKey();
    const QByteArrayList values = {"a", "", "b"};
    QByteArrayList res;
    {
        TRedis redis;
        QCOMPARE(redis.rpush(key, values), 3);
        QCOMPARE(redis.lindex(key, 1), QByteArray(""));
        res = redis.lrange(key, 0, -1);
    }
    Tf::currentDatabaseContext()->release();
    QVERIFY(TRedis().del(key));
    QCOMPARE(res, values);
}


void TestRedis::lindex_data()
{
    QTest::addColumn<int>("index");
    QTest::addColumn<QByteArray>("expected");

    QTest::newRow("first") << 0 << QByteArray("a");
    QTest::newRow("second") << 1 << QByteArray("b");
    QTest::newRow("last") << -1 << QByteArray("c");
    QTest::newRow("beyond the end") << 3 << QByteArray();
    QTest::newRow("before the start") << -4 << QByteArray();
}


void TestRedis::lindex()
{
    QFETCH(int, index);
    QFETCH(QByteArray, expected);

    TRedis redis;
    const QByteArray key = uniqueKey();
    QCOMPARE(redis.rpush(key, {"a", "b", "c"}), 3);
    QCOMPARE(redis.lindex(key, index), expected);
    QCOMPARE(redis.lindex(key, index).isNull(), expected.isNull());
    QVERIFY(redis.del(key));
}


void TestRedis::largeList()
{
    // The reply is received in many pieces
    TRedis redis;
    const QByteArray key = uniqueKey();
    QByteArrayList values;
    for (int i = 0; i < 5000; ++i) {
        values << QByteArray::number(i) + QByteArray(i % 300, 'x');
    }

    QCOMPARE(redis.rpush(key, values), values.count());
    QVERIFY(redis.lrange(key, 0, -1) == values);
    QCOMPARE(redis.lindex(key, 4999), values.last());
    QVERIFY(redis.del(key));
}


void TestRedis::hash()
{
    TRedis redis;
    const QByteArray key = uniqueKey();

    QCOMPARE(redis.hlen(key), 0);  // not exist
    QVERIFY(!redis.hexists(key, "f1"));
    QCOMPARE(redis.hget(key, "f1"), QByteArray());

    QVERIFY(redis.hset(key, "f1", "v1"));  // new field
    QVERIFY(!redis.hset(key, "f1", "v2"));  // updated, but returns false
    QCOMPARE(redis.hget(key, "f1"), QByteArray("v2"));

    QVERIFY(!redis.hsetNx(key, "f1", "v3"));  // not updated
    QCOMPARE(redis.hget(key, "f1"), QByteArray("v2"));
    QVERIFY(redis.hsetNx(key, "f2", allBytes()));
    QCOMPARE(redis.hget(key, "f2"), allBytes());

    QVERIFY(redis.hset(key, "", ""));  // empty field and value
    QVERIFY(redis.hexists(key, ""));
    QCOMPARE(redis.hget(key, ""), QByteArray(""));
    QVERIFY(!redis.hget(key, "").isNull());
    QVERIFY(redis.hget(key, "f3").isNull());
    QCOMPARE(redis.hlen(key), 3);
    QVERIFY(redis.del(key));
}


void TestRedis::hashString()
{
    TRedis redis;
    const QByteArray key = uniqueKey();
    const QString value = QString::fromUtf8("こんにちは\r\n世界 😀");

    QVERIFY(redis.hsets(key, "項目", value));
    QCOMPARE(redis.hgets(key, "項目"), value);
    QVERIFY(!redis.hsetsNx(key, "項目", "other"));
    QCOMPARE(redis.hgets(key, "項目"), value);
    QVERIFY(redis.hsetsNx(key, "f2", "other"));
    QCOMPARE(redis.hgets(key, "f2"), QString("other"));
    QVERIFY(redis.del(key));
}


void TestRedis::hashDel()
{
    TRedis redis;
    const QByteArray key = uniqueKey();

    QVERIFY(!redis.hdel(key, "a"));  // not exist
    for (auto &f : QByteArrayList({"a", "b", "c", "d"})) {
        QVERIFY(redis.hset(key, f, "value"));
    }
    QVERIFY(redis.hdel(key, "a"));
    QVERIFY(!redis.hdel(key, "a"));
    QCOMPARE(redis.hdel(key, QByteArrayList({"a", "b", "c"})), 2);
    QCOMPARE(redis.hlen(key), 1);
    QVERIFY(redis.hdel(key, "d"));
    QVERIFY(!redis.exists(key));  // removed with the last field
}


void TestRedis::hashGetAll()
{
    TRedis redis;
    const QByteArray key = uniqueKey();
    QMap<QByteArray, QByteArray> expected;

    for (int i = 0; i < 1000; ++i) {
        const QByteArray field = "field" + QByteArray::number(i);
        const QByteArray value = QByteArray(i % 200 + 1, 'v');
        expected[field] = value;
        QVERIFY(redis.hset(key, field, value));
    }

    QMap<QByteArray, QByteArray> actual;
    const auto all = redis.hgetAll(key);
    for (auto &p : all) {
        actual[p.first] = p.second;
    }
    QCOMPARE(all.count(), expected.count());
    QVERIFY(actual == expected);
    QVERIFY(redis.del(key));
}


void TestRedis::hashGetAllEmpty()
{
    TRedis redis;
    QElapsedTimer timer;
    timer.start();
    QVERIFY(redis.hgetAll(uniqueKey()).isEmpty());  // not exist
    QVERIFY(redis.isOpen());
    QVERIFY(timer.elapsed() < 2000);  // not timed out
}


void TestRedis::hashGetAllEmptyValue()
{
    const QByteArray key = uniqueKey();
    QList<QPair<QByteArray, QByteArray>> res;
    {
        TRedis redis;
        QVERIFY(redis.hset(key, "field1", ""));
        QVERIFY(redis.hset(key, "", "value2"));
        res = redis.hgetAll(key);
    }
    Tf::currentDatabaseContext()->release();
    QVERIFY(TRedis().del(key));
    QCOMPARE(res.count(), 2);
    QVERIFY(res.contains(qMakePair(QByteArray("field1"), QByteArray(""))));
    QVERIFY(res.contains(qMakePair(QByteArray(""), QByteArray("value2"))));
}


void TestRedis::wrongType()
{
    TRedis redis;
    const QByteArray str = uniqueKey();
    const QByteArray list = uniqueKey();
    QVERIFY(redis.set(str, "value"));
    QCOMPARE(redis.rpush(list, {"a"}), 1);

    // The server returns WRONGTYPE errors
    QCOMPARE(redis.get(list), QByteArray());
    QCOMPARE(redis.getSet(list, "x"), QByteArray());
    QCOMPARE(redis.rpush(str, {"a"}), 0);
    QCOMPARE(redis.lpush(str, {"a"}), 0);
    QCOMPARE(redis.llen(str), -1);
    QCOMPARE(redis.lrange(str, 0, -1), QByteArrayList());
    QCOMPARE(redis.lindex(str, 0), QByteArray());
    QVERIFY(!redis.hset(str, "f", "v"));
    QCOMPARE(redis.hget(str, "f"), QByteArray());
    QCOMPARE(redis.hlen(str), -1);
    QCOMPARE(redis.hdel(str, QByteArrayList({"f"})), 0);
    QVERIFY(redis.hgetAll(str).isEmpty());

    // The connection and the values are not affected
    QVERIFY(redis.isOpen());
    QCOMPARE(redis.get(str), QByteArray("value"));
    QCOMPARE(redis.lrange(list, 0, -1), QByteArrayList({"a"}));
    QCOMPARE(redis.del({str, list}), 2);
}


void TestRedis::commandError()
{
    TRedis redis;
    auto &db = Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::Redis);

    QVERIFY(db->command("PING"));
    QVERIFY(db->command("  PING   hello  "));  // extra spaces are ignored
    QVERIFY(!db->command("NO_SUCH_COMMAND"));
    QVERIFY(!db->command("GET"));  // wrong number of arguments
    QVERIFY(redis.isOpen());
    QVERIFY(db->command("PING"));
}


void TestRedis::flushDb()
{
    // Uses the last database not to remove data in the default one
    TRedis redis;
    auto &db = Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::Redis);
    auto *driver = dynamic_cast<TRedisDriver *>(db->driver());
    QVERIFY(driver);

    const QByteArray key = uniqueKey();
    QVERIFY(redis.setEx(key, "value", 60));

    QVERIFY(db->command("SELECT 15"));
    QVariantList resp;
    bool ok = driver->request({"DBSIZE"}, resp);
    int size = resp.value(0).toInt();
    if (!ok || size > 0) {
        db->command("SELECT 0");
        QVERIFY(ok);
        QSKIP("Redis database 15 is not empty");
    }

    bool res = redis.set("a", "1") && redis.set("b", "2") && redis.exists("a");
    redis.flushDb();
    bool exists = redis.exists("a") || redis.exists("b");
    QVERIFY(db->command("SELECT 0"));
    QVERIFY(res);
    QVERIFY(!exists);
    QVERIFY(redis.del(key));  // the other database is not affected
}


void TestRedis::reconnect()
{
    const QByteArray key = uniqueKey();
    QElapsedTimer timer;
    timer.start();
    {
        TRedis redis;
        QVERIFY(redis.setEx(key, "value", 60));

        // Closed by the server
        auto &db = Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::Redis);
        db->command("QUIT");
        QCOMPARE(redis.get(key), QByteArray());
        QVERIFY(!redis.isOpen());
        QVERIFY(!redis.set(key, "x"));
        QVERIFY(!redis.exists(key));
        QCOMPARE(redis.llen(key), -1);
        QVERIFY(redis.lrange(key, 0, -1).isEmpty());
    }
    Tf::currentDatabaseContext()->release();

    TRedis redis;
    QVERIFY(redis.isOpen());
    QCOMPARE(redis.get(key), QByteArray("value"));
    QVERIFY(timer.elapsed() < 3000);  // no command waits for the timeout
    QVERIFY(redis.del(key));
}


void TestRedis::connectToUnknownHost()
{
    // Must not connect to the server on this machine
    TRedisDriver driver;
    QVERIFY(!driver.open("", "", "", "unknown-host.invalid", 0, ""));
    QVERIFY(!driver.isOpen());
}


void TestRedis::concurrentAccess()
{
    constexpr int THREADS = 8;
    constexpr int COUNT = 200;
    std::atomic<int> errors {0};
    const QByteArray list = uniqueKey();

    std::vector<std::unique_ptr<QThread>> threads;
    for (int i = 0; i < THREADS; ++i) {
        threads.emplace_back(QThread::create([&errors, &list, i]() {
            TDatabaseContext context;
            TDatabaseContext::setCurrentDatabaseContext(&context);
            {
                TRedis redis;
                const QByteArray key = uniqueKey();
                for (int j = 0; j < COUNT; ++j) {
                    const QByteArray value = QByteArray::number(i) + ":" + QByteArray::number(j) + QByteArray(j * 10, 'x');
                    if (!redis.setEx(key, value, 60) || redis.get(key) != value || redis.rpush(list, {value}) <= 0) {
                        errors++;
                    }
                }
                redis.del(key);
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

    TRedis redis;
    QCOMPARE(errors.load(), 0);
    QCOMPARE(redis.llen(list), THREADS * COUNT);
    QVERIFY(redis.del(list));
}


// A connection returned to the pool is used by another thread, while the event
// loop of the previous thread is running
void TestRedis::useInAnotherThread()
{
    const QByteArray key = uniqueKey();

    for (int i = 0; i < 10; ++i) {
        {
            TRedis redis;
            QVERIFY(redis.setEx(key, "value", 60));
        }
        Tf::currentDatabaseContext()->release();

        QByteArray value;
        std::unique_ptr<QThread> thread(QThread::create([&]() {
            TDatabaseContext context;
            TDatabaseContext::setCurrentDatabaseContext(&context);
            {
                TRedis redis;
                value = redis.get(key);
            }
            TDatabaseContext::setCurrentDatabaseContext(nullptr);
        }));
        thread->start();
        thread->wait();
        QCOMPARE(value, QByteArray("value"));

        QEventLoop eventLoop;
        eventLoop.processEvents();
    }

    TRedis redis;
    QVERIFY(redis.del(key));
}


TF_TEST_MAIN(TestRedis)
#include "redis.moc"

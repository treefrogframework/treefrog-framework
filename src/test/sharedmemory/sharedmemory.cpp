#include <TfTest/TfTest>
#include "tsharedmemory.h"
#include "tglobal.h"
#include <iostream>


namespace {
TSharedMemory sharedMomory("testshared.shm");
}


class TestSharedMemory : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();

    void attach();
    void test1();
    void test2_data();
    void test2();
    void keptAfterCreatorDeleted();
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

void TestSharedMemory::initTestCase()
{
    sharedMomory.unlink();
    QVERIFY(sharedMomory.create(100 * 1024 * 1024));
}

void TestSharedMemory::cleanupTestCase()
{
    sharedMomory.unlink();
}

void TestSharedMemory::attach()
{
    QVERIFY(!sharedMomory.attach());  // Already attached by create()
    bool res = sharedMomory.detach();
    QVERIFY(res);
    res = sharedMomory.attach();
    QVERIFY(res);
    Tf::msleep(1000);
    res = sharedMomory.detach();
    QVERIFY(res);
    Tf::msleep(1000);
    res = sharedMomory.attach();
    QVERIFY(res);
    res = sharedMomory.detach();
    QVERIFY(res);
}

void TestSharedMemory::test1()
{
    sharedMomory.attach();
    QVERIFY(sharedMomory.size() == 100 * 1024 * 1024);

    // Lock and unlock
    auto ptr = sharedMomory.data();
    QVERIFY(ptr != nullptr);
    bool res = sharedMomory.lock();
    QVERIFY(res);
    res = sharedMomory.lock();  // relocking by the same thread
    QVERIFY(!res);
    res = sharedMomory.unlock();
    QVERIFY(res);
    res = sharedMomory.lock();
    QVERIFY(res);
    res = sharedMomory.unlock();
    QVERIFY(res);
    QVERIFY(ptr == sharedMomory.data());
    QVERIFY(sharedMomory.detach());
}

void TestSharedMemory::test2_data()
{
    QTest::addColumn<QByteArray>("string");

    QTest::newRow("1") << QUuid::createUuid().toByteArray();
    QTest::newRow("2") << QUuid::createUuid().toByteArray();
    QTest::newRow("3") << randomString(128);
    QTest::newRow("4") << randomString(256);
    QTest::newRow("5") << randomString(1024);
}

void TestSharedMemory::test2()
{
    QFETCH(QByteArray, string);

    bool res = sharedMomory.attach();
    QVERIFY(res);
    auto ptr = sharedMomory.data();
    res = sharedMomory.lock();
    QVERIFY(res);
    std::memcpy(ptr, string.data(), string.length());
    sharedMomory.unlock();
    res = sharedMomory.detach();
    QVERIFY(res);

    res = sharedMomory.attach();
    QVERIFY(res);
    res = sharedMomory.lock();
    QVERIFY(res);
    int cmp = strncmp((char *)sharedMomory.data(), string.data(), string.length());
    QVERIFY(cmp == 0);
    sharedMomory.unlock();
    QVERIFY(sharedMomory.detach());
}

// The created memory must be available until unlink(), even if no one attaches it
void TestSharedMemory::keptAfterCreatorDeleted()
{
    const QString name = "testkept.shm";
    const QByteArray data = "Hello world";
    {
        TSharedMemory creator(name);
        creator.unlink();
        QVERIFY(creator.create(1024 * 1024));
        std::memcpy(creator.data(), data.data(), data.length());
    }

    for (int i = 0; i < 2; i++) {
        TSharedMemory memory(name);
        QVERIFY(memory.attach());
        QCOMPARE(QByteArray((const char *)memory.data(), data.length()), data);
    }

    // Creates it again in a larger size
    {
        TSharedMemory creator(name);
        QVERIFY(creator.create(2 * 1024 * 1024));
    }
    {
        TSharedMemory memory(name);
        QVERIFY(memory.attach());
        QVERIFY(memory.size() >= 2 * 1024 * 1024);
    }

    TSharedMemory(name).unlink();
    QVERIFY(!TSharedMemory(name).attach());
}

TF_TEST_MAIN(TestSharedMemory)
#include "sharedmemory.moc"

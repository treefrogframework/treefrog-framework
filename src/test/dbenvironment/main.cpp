#include <TfTest/TfTest>
#include <TSqlQuery>

// Tests that the unit tests use the section 'test' of the settings files of databases


class TestDbEnvironment : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void environment();
    void connectedDatabase();
    void kvsSettings();
    void cacheSettings();
    void changeEnvironment();
};


static void removeFiles()
{
    for (auto &file : {"dev.sqlite", "test.sqlite", "product.sqlite"}) {
        QFile::remove(file);
    }
}


void TestDbEnvironment::initTestCase()
{
    removeFiles();
}


void TestDbEnvironment::cleanupTestCase()
{
    removeFiles();
}


void TestDbEnvironment::environment()
{
    QCOMPARE(Tf::app()->databaseEnvironment(), QString("test"));
    QCOMPARE(Tf::app()->sqlDatabaseSettings(0).value("DatabaseName").toString(), QString("test.sqlite"));
}


// Not only the settings but the connection must be of the section 'test'
void TestDbEnvironment::connectedDatabase()
{
    TSqlQuery query;
    QVERIFY(query.exec("PRAGMA database_list"));
    QVERIFY(query.next());
    QCOMPARE(QFileInfo(query.value(2).toString()).fileName(), QString("test.sqlite"));
    QVERIFY(!QFile::exists("product.sqlite"));
}


void TestDbEnvironment::kvsSettings()
{
    QCOMPARE(Tf::app()->kvsSettings(Tf::KvsEngine::Redis).value("HostName").toString(), QString("redis.test"));
}


// The database for the cache is added after the databases of the environment
void TestDbEnvironment::cacheSettings()
{
    QCOMPARE(Tf::app()->sqlDatabaseSettingsCount(), 2);
    QCOMPARE(Tf::app()->databaseIdForCache(), 1);
    QCOMPARE(Tf::app()->sqlDatabaseSettings(1).value("DatabaseName").toString(), QString("cache.sqlite"));
}


void TestDbEnvironment::changeEnvironment()
{
    Tf::app()->setDatabaseEnvironment("dev");
    QCOMPARE(Tf::app()->sqlDatabaseSettings(0).value("DatabaseName").toString(), QString("dev.sqlite"));
    QVERIFY(!Tf::app()->isKvsAvailable(Tf::KvsEngine::Redis));  // no section of 'dev'
    cacheSettings();

    Tf::app()->setDatabaseEnvironment("test");
    environment();
    kvsSettings();
    cacheSettings();
}


TF_TEST_MAIN(TestDbEnvironment)
#include "main.moc"

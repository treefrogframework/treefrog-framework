#include <TfTest/TfTest>
#include <TAppSettings>
#include <atomic>
#include <barrier>
#include <latch>
#include <thread>
#include <vector>

// Tests that the settings can be read by several threads while they are loaded

constexpr int THREADS = 8;
constexpr int CONFIG_FILES = 300;


class TestConfigThreads : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void appSettings();
    void config();
    void configNotFound();
};


static QString configName(int num)
{
    return "threadstest" + QString::number(num);
}


static QString configFilePath(int num)
{
    return Tf::app()->configPath() + configName(num) + ".ini";
}


// Runs the function in the threads at the same time, and returns the total of the results
template <class Function>
static int runInThreads(Function function)
{
    std::atomic<int> total {0};
    std::latch start(THREADS);
    std::vector<std::thread> threads;

    for (int i = 0; i < THREADS; ++i) {
        threads.emplace_back([&, i]() {
            start.arrive_and_wait();
            total += function(i);
        });
    }
    for (auto &th : threads) {
        th.join();
    }
    return total;
}


void TestConfigThreads::initTestCase()
{
    for (int i = 0; i < CONFIG_FILES; ++i) {
        QFile file(configFilePath(i));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("Number=" + QByteArray::number(i) + "\n");
    }
}


void TestConfigThreads::cleanupTestCase()
{
    for (int i = 0; i < CONFIG_FILES; ++i) {
        QFile::remove(configFilePath(i));
    }
}


// Must be the first test, because the values are loaded only once
void TestConfigThreads::appSettings()
{
    const auto keys = Tf::appSettings()->keys();
    const int errors = runInThreads([&](int) {
        int err = 0;
        for (int n = 0; n < 100; ++n) {
            for (auto key : keys) {
                Tf::appSettings()->value(key);
            }
            err += (Tf::appSettings()->value(Tf::ListenPort).toInt() != 8800);
        }
        return err;
    });
    QCOMPARE(errors, 0);

    // A key that isn't in application.ini has the default value
    QVERIFY(!Tf::appSettings()->readValue("CacheNothing").isValid());
    QCOMPARE(Tf::appSettings()->value(Tf::SqlDatabaseSettingsFiles).toString(), Tf::appSettings()->readValue("SqlDatabaseSettingsFiles").toString());
}


void TestConfigThreads::config()
{
    const QString firstName = configName(0);  // Not a temporary, to avoid -Wdangling-reference of GCC
    const QVariantMap &first = Tf::conf(firstName);

    // Loads each of the files in all the threads at the same time, and keeps reading the others
    std::barrier sync(THREADS);
    const int errors = runInThreads([&](int) {
        int err = 0;
        for (int i = 0; i < CONFIG_FILES; ++i) {
            sync.arrive_and_wait();
            for (int n = 0; n < 200; ++n) {
                const int num = (n % 2) ? i : n % (i + 1);
                err += (Tf::conf(configName(num)).value("Number", -1).toInt() != num);
            }
        }
        return err;
    });
    QCOMPARE(errors, 0);

    // The reference is still valid after the other files were loaded
    QCOMPARE(&first, &Tf::conf(configName(0)));
    QCOMPARE(first.value("Number").toInt(), 0);
}


void TestConfigThreads::configNotFound()
{
    const int errors = runInThreads([](int id) {
        return (int)!Tf::conf("notfound" + QString::number(id % 2)).isEmpty();
    });
    QCOMPARE(errors, 0);
}


TF_TEST_SQLLESS_MAIN(TestConfigThreads)
#include "main.moc"

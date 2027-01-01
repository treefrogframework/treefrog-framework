//
// Tests of the settings of the MPM in the application.ini
//
#include <QtTest/QtTest>
#include <TWebApplication>
#include <cstdio>
#include <cstring>

// The values are kept while a process is running, so they are read by a child process
static constexpr const char *CHILD_OPTION = "--child";


class TestMpmSettings : public QObject {
    Q_OBJECT
private slots:
    void settings_data();
    void settings();
};


void TestMpmSettings::settings_data()
{
    QTest::addColumn<QByteArray>("mpm");
    QTest::addColumn<bool>("setThread");  // by setMultiProcessingModule()
    QTest::addColumn<QByteArray>("result");  // MPM, processes and threads

    const QByteArray thread = QByteArray::number((int)TWebApplication::MultiProcessingModule::Thread) + " 2 3";
#ifdef Q_OS_LINUX
    const QByteArray uring = QByteArray::number((int)TWebApplication::MultiProcessingModule::Uring) + " 4 5";
    const QByteArray epoll = QByteArray::number((int)TWebApplication::MultiProcessingModule::Epoll) + " 6 128";
#else
    // Not supported, so runs as 'thread'
    const QByteArray uring = thread;
    const QByteArray epoll = thread;
#endif

    QTest::newRow("thread") << QByteArray("thread") << false << thread;
    QTest::newRow("upper case") << QByteArray("THREAD") << false << thread;
    QTest::newRow("uring") << QByteArray("uring") << false << uring;
    QTest::newRow("epoll") << QByteArray("epoll") << false << epoll;
    QTest::newRow("unknown") << QByteArray("hoge") << false << thread;
    QTest::newRow("empty") << QByteArray("") << false << thread;
    QTest::newRow("uring, set thread") << QByteArray("uring") << true << thread;
    QTest::newRow("epoll, set thread") << QByteArray("epoll") << true << thread;
}


void TestMpmSettings::settings()
{
    QFETCH(QByteArray, mpm);
    QFETCH(bool, setThread);
    QFETCH(QByteArray, result);

    // An application root in a temporary directory
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(QDir(root.path()).mkpath("config"));
    QFile ini(root.filePath("config/application.ini"));
    QVERIFY(ini.open(QIODevice::WriteOnly));
    ini.write("ListenPort=8800\nMultiProcessingModule=" + mpm + "\n"
              "MPM.thread.MaxAppServers=2\nMPM.thread.MaxThreadsPerAppServer=3\n"
              "MPM.uring.MaxAppServers=4\nMPM.uring.MaxThreadsPerAppServer=5\n"
              "MPM.epoll.MaxAppServers=6\n");
    ini.close();

    QProcess child;
    child.start(QCoreApplication::applicationFilePath(), {CHILD_OPTION, root.path(), (setThread ? "thread" : "")});
    QVERIFY(child.waitForFinished());
    QCOMPARE(child.exitStatus(), QProcess::NormalExit);
    QCOMPARE(child.exitCode(), 0);
    QCOMPARE(child.readAllStandardOutput().trimmed(), result);
}


int main(int argc, char *argv[])
{
    if (argc == 4 && !strcmp(argv[1], CHILD_OPTION)) {
        char *args[] = {argv[0], argv[2], nullptr};
        int count = 2;
        TWebApplication app(count, args);
        if (argv[3][0]) {
            app.multiProcessingModule();  // Overridden even after the setting was read
            app.setMultiProcessingModule(TWebApplication::MultiProcessingModule::Thread);
        }
        std::printf("%d %d %d\n", (int)app.multiProcessingModule(), app.maxNumberOfAppServers(), app.maxNumberOfThreadsPerAppServer());
        return 0;
    }

    QCoreApplication app(argc, argv);
    TestMpmSettings test;
    return QTest::qExec(&test, argc, argv);
}

#include "main.moc"

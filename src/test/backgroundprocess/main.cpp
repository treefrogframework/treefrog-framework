#include <TfTest/TfTest>
#include <QAtomicInt>
#include <TBackgroundProcess>
#include <TBackgroundProcessHandler>

static QAtomicInt processDeleted;
static QAtomicInt handlerDeleted;
static QAtomicInt handlerDeletedFirst;
static QAtomicInt finishedCount;
static QAtomicInt errorCount;


class Handler : public TBackgroundProcessHandler {
    Q_OBJECT
public:
    ~Handler()
    {
        handlerDeletedFirst = (processDeleted.loadAcquire() == 0);
        handlerDeleted++;
    }

protected slots:
    void handleFinished(int, QProcess::ExitStatus) override { finishedCount++; }
    void handleErrorOccurred(QProcess::ProcessError) override { errorCount++; }
};


class TestBackgroundProcess : public QObject {
    Q_OBJECT
private slots:
    void init();
    void autoDelete_data();
    void autoDelete();
    void notAutoDeleteProcess_data();
    void notAutoDeleteProcess();
    void notAutoDeleteHandler();

private:
    static TBackgroundProcess *createProcess();
    // Lists the test functions and exits
    static QString program(bool startable) { return (startable) ? QCoreApplication::applicationFilePath() : QString("/no/such/program"); }
};


TBackgroundProcess *TestBackgroundProcess::createProcess()
{
    auto *process = new TBackgroundProcess;
    connect(process, &QObject::destroyed, []() { processDeleted++; });
    return process;
}


void TestBackgroundProcess::init()
{
    processDeleted = 0;
    handlerDeleted = 0;
    handlerDeletedFirst = 0;
    finishedCount = 0;
    errorCount = 0;
}


void TestBackgroundProcess::autoDelete_data()
{
    QTest::addColumn<bool>("useHandler");
    QTest::addColumn<bool>("startable");

    QTest::newRow("handler") << true << true;
    QTest::newRow("no handler") << false << true;
    QTest::newRow("handler, failed to start") << true << false;
    QTest::newRow("no handler, failed to start") << false << false;
}


void TestBackgroundProcess::autoDelete()
{
    QFETCH(bool, useHandler);
    QFETCH(bool, startable);

    auto *process = createProcess();
    process->start(program(startable), {"-functions"}, QIODevice::ReadOnly, (useHandler ? new Handler : nullptr));

    QTRY_COMPARE(processDeleted.loadAcquire(), 1);
    QCOMPARE(handlerDeleted.loadAcquire(), (int)useHandler);
    QCOMPARE(handlerDeletedFirst.loadAcquire(), (int)useHandler);  // so that it can use backgroundProcess()
    QCOMPARE(finishedCount.loadAcquire(), (int)(useHandler && startable));
    QCOMPARE(errorCount.loadAcquire(), (int)(useHandler && !startable));
}


void TestBackgroundProcess::notAutoDeleteProcess_data()
{
    QTest::addColumn<bool>("startable");

    QTest::newRow("started") << true;
    QTest::newRow("failed to start") << false;
}


void TestBackgroundProcess::notAutoDeleteProcess()
{
    QFETCH(bool, startable);

    auto *process = createProcess();
    process->setAutoDelete(false);
    process->start(program(startable), {"-functions"}, QIODevice::ReadOnly, new Handler);

    QTRY_COMPARE(handlerDeleted.loadAcquire(), 1);
    QTest::qWait(200);
    QCOMPARE(processDeleted.loadAcquire(), 0);

    process->deleteLater();
    QTRY_COMPARE(processDeleted.loadAcquire(), 1);
}


void TestBackgroundProcess::notAutoDeleteHandler()
{
    auto *handler = new Handler;
    handler->setAutoDelete(false);
    auto *process = createProcess();
    process->start(program(true), {"-functions"}, QIODevice::ReadOnly, handler);

    QTRY_COMPARE(processDeleted.loadAcquire(), 1);
    QTest::qWait(200);
    QCOMPARE(handlerDeleted.loadAcquire(), 0);
    QVERIFY(handler->backgroundProcess() == nullptr);  // not a dangling pointer

    handler->deleteLater();
    QTRY_COMPARE(handlerDeleted.loadAcquire(), 1);
}

TF_TEST_MAIN(TestBackgroundProcess)
#include "main.moc"

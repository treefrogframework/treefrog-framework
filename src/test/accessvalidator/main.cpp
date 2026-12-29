//
// Tests of the access rules with the action names in the URL. The name checked by the rules
// must be that of the action executed. A server runs in this process and clients access it
// by raw sockets.
//
#include <TfTest/TfTest>
#include "tdispatcher.h"
#include "tthreadapplicationserver.h"
#include "../uringserver/client.h"
#include <TActionController>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <atomic>

static std::atomic<int> executedCount {0};


class ApplicationController : public TActionController {
    Q_OBJECT
public:
    bool sessionEnabled() const override { return false; }
};
T_DEFINE_CONTROLLER(ApplicationController)


// Allows the actions except for the denied ones
class AllowController : public ApplicationController {
    Q_OBJECT
public slots:
    void index() { renderText("index"); }
    void show(const QString &id) { renderText("show " + id); }
    void admin() { execute(); }
    void admin(const QString &) { execute(); }
    void admin(const QString &, const QString &) { execute(); }

protected:
    void execute()
    {
        executedCount++;
        renderText("executed");
    }
    void setAccessRules() override { setDenyUnauthenticatedUser("admin"); }
    bool preFilter() override
    {
        if (!validateAccess(nullptr)) {
            renderErrorResponse(Tf::StatusCode::Forbidden);
            return false;
        }
        return true;
    }
};
T_DEFINE_CONTROLLER(AllowController)


// Denies the actions except for the allowed ones
class DenyController : public AllowController {
    Q_OBJECT
protected:
    void setAccessRules() override
    {
        setDenyDefault();
        setAllowUnauthenticatedUser(QStringList {"index", "show"});
    }
};
T_DEFINE_CONTROLLER(DenyController)


class TestAccessValidator : public QObject {
    Q_OBJECT
private slots:
    void allowed_data();
    void allowed();
    void denied_data();
    void denied();
    void dispatcher_data();
    void dispatcher();
};


void TestAccessValidator::allowed_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<QByteArray>("body");

    for (const char *controller : {"/allow", "/deny"}) {
        const QByteArray c = controller;
        QTest::newRow((c + " default").data()) << c << QByteArray("index");
        QTest::newRow((c + " index").data()) << c + "/index" << QByteArray("index");
        QTest::newRow((c + " show").data()) << c + "/show/5" << QByteArray("show 5");
        QTest::newRow((c + " encoded").data()) << c + "/sh%6fw/5" << QByteArray("show 5");
    }
}


void TestAccessValidator::allowed()
{
    QFETCH(QByteArray, path);
    QFETCH(QByteArray, body);

    Client client;
    auto res = client.get(path);
    QCOMPARE(res.status, 200);
    QCOMPARE(res.body, body);
}


void TestAccessValidator::denied_data()
{
    QTest::addColumn<QByteArray>("path");

    for (const char *controller : {"/allow", "/deny"}) {
        for (const char *action : {
                 "/admin", "/admin/5", "/admin/5/6", "/%61dmin/5",
                 // The signature and NUL, where the lookup of the slot ends
                 "/admin()%00", "/admin%28%29%00", "/admin()%00/5", "/admin()%00abc/5",
                 "/admin(QString)%00", "/admin(QString)%00/5", "/admin(QString)%00/5/6", "/admin(%20QString%20)%00/5",
                 "/admin(QString,QString)%00/5/6", "/admin(const%20QString&)%00/5",
                 // Others
                 "/admin%00", "/admin%00/5", "/admin()", "/admin(QString)/5", "/admin(/5", "/admin%20/5", "/%20admin/5",
                 "/admin%0a/5", "/Admin/5", "/AllowController::admin/5"}) {
            const QByteArray path = QByteArray(controller) + action;
            QTest::newRow(path.data()) << path;
        }
    }
}


void TestAccessValidator::denied()
{
    QFETCH(QByteArray, path);

    executedCount = 0;
    Client client;
    auto res = client.get(path);
    QVERIFY2(res.status == 403 || res.status == 404, QByteArray::number(res.status).data());
    QCOMPARE(executedCount.load(), 0);
}


void TestAccessValidator::dispatcher_data()
{
    QTest::addColumn<QByteArray>("name");
    QTest::addColumn<int>("argCount");
    QTest::addColumn<QByteArray>("signature");  // empty if not found

    QTest::newRow("no argument") << QByteArray("admin") << 0 << QByteArray("admin()");
    QTest::newRow("1 argument") << QByteArray("admin") << 1 << QByteArray("admin(QString)");
    QTest::newRow("more arguments") << QByteArray("admin") << 5 << QByteArray("admin(QString,QString)");
    QTest::newRow("less arguments") << QByteArray("show") << 0 << QByteArray("show(QString)");
    QTest::newRow("base class") << QByteArray("index") << 0 << QByteArray("index()");
    QTest::newRow("none") << QByteArray("none") << 0 << QByteArray();
    QTest::newRow("empty") << QByteArray() << 0 << QByteArray();
    QTest::newRow("signature") << QByteArray("admin()") << 0 << QByteArray();
    QTest::newRow("NUL") << QByteArray("admin()\0", 8) << 0 << QByteArray();
    QTest::newRow("NUL, 1 argument") << QByteArray("admin(QString)\0", 15) << 1 << QByteArray();
    QTest::newRow("after NUL") << QByteArray("admin()\0abc", 11) << 0 << QByteArray();
}


void TestAccessValidator::dispatcher()
{
    QFETCH(QByteArray, name);
    QFETCH(int, argCount);
    QFETCH(QByteArray, signature);

    TDispatcher<TActionController> dispatcher("denycontroller");
    const QMetaMethod method = dispatcher.method(name, argCount);
    QCOMPARE(method.isValid(), !signature.isEmpty());
    QCOMPARE(method.methodSignature(), signature);
    QCOMPARE(dispatcher.hasMethod(name), !signature.isEmpty());
}


int main(int argc, char *argv[])
{
    // An application root in a temporary directory
    QTemporaryDir root;
    QFile ini(root.filePath("config/application.ini"));
    if (!root.isValid() || !QDir(root.path()).mkpath("config") || !ini.open(QIODevice::WriteOnly)) {
        return 1;
    }
    ini.write("ListenPort=8800\nMultiProcessingModule=thread\nMPM.thread.MaxAppServers=1\nMPM.thread.MaxThreadsPerAppServer=4\n"
              "HttpKeepAliveTimeout=5\n");
    ini.close();

    QByteArray path = root.path().toLocal8Bit();
    char *args[] = {argv[0], path.data(), nullptr};
    int count = 2;
    TWebApplication app(count, args);
    Tf::setupSystemLogger(new TStdErrSystemLogger);
    Tf::setupAppLoggers();
    app.setDatabaseEnvironment("test");

    int sd = TApplicationServerBase::nativeListen(QHostAddress::LocalHost, 0);
    sockaddr_in addr {};
    socklen_t len = sizeof(addr);
    if (sd <= 0 || ::getsockname(sd, (sockaddr *)&addr, &len) < 0) {
        return 1;
    }
    serverPort = ntohs(addr.sin_port);

    auto *server = TThreadApplicationServer::instance(sd);
    if (!server->start(false)) {
        return 1;
    }

    TestAccessValidator test;
    int ret = QTest::qExec(&test, argc, argv);
    server->stop();
    return ret;
}

#include "main.moc"

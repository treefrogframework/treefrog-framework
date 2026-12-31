//
// Tests of CORS. Servers of MPM thread and uring run in this process and clients access them by raw
// sockets.
//
#include <TfTest/TfTest>
#include "tcorspolicy.h"
#include "tthreadapplicationserver.h"
#include "turingserver.h"
#include "../uringserver/client.h"
#include <TActionController>
#include <THttpRequest>
#include <THttpResponseHeader>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <algorithm>
#include <atomic>

static std::atomic<int> calledCount {0};
static int threadPort = 0;
static int uringPort = 0;

static const QByteArray ORIGIN = "https://a.example.com";


class ApplicationController : public TActionController {
    Q_OBJECT
};
T_DEFINE_CONTROLLER(ApplicationController)


class TestController : public ApplicationController {
    Q_OBJECT
public:
    bool preFilter() override
    {
        calledCount++;
        return true;
    }
public slots:
    void index() { renderText("ok"); }
    void error() { throw RuntimeException("error", __FILE__, __LINE__); }
    void flush()
    {
        renderText("ok");
        flushResponse();
    }
    void own()
    {
        httpResponse().header().setRawHeader("Access-Control-Allow-Origin", "https://own.example.com");
        renderText("ok");
    }
};
T_DEFINE_CONTROLLER(TestController)


// Names and values of the headers related to CORS, sorted by name
static QByteArray corsHeaders(const QByteArray &header)
{
    QByteArrayList list;
    for (auto &line : header.split('\n')) {
        if (line.startsWith("Access-Control-") || line == "Vary: Origin\r") {
            list << line.trimmed().replace("Access-Control-", "");
        }
    }
    std::sort(list.begin(), list.end());
    return list.join('|');
}


class TestCors : public QObject {
    Q_OBJECT
private slots:
    void policy_data();
    void policy();
    void response_data();
    void response();
    void csrf_data();
    void csrf();
};


void TestCors::policy_data()
{
    using L = QStringList;
    QTest::addColumn<QStringList>("origins");
    QTest::addColumn<bool>("credentials");
    QTest::addColumn<QByteArray>("origin");
    QTest::addColumn<QByteArray>("result");

    const QByteArray ok = "Allow-Origin: https://a.example.com|Vary: Origin";
    const QByteArray vary = "Vary: Origin";
    const QByteArray any = "Allow-Origin: *";
    QTest::newRow("disabled") << L {} << true << ORIGIN << QByteArray();
    QTest::newRow("empty") << L {""} << true << ORIGIN << QByteArray();
    QTest::newRow("one") << L {"https://a.example.com"} << false << ORIGIN << ok;
    QTest::newRow("list") << L {"http://b", " https://a.example.com "} << false << ORIGIN << ok;
    QTest::newRow("quoted list") << L {"http://b,https://a.example.com"} << false << ORIGIN << ok;
    QTest::newRow("upper case") << L {"HTTPS://A.example.com"} << false << ORIGIN << ok;
    QTest::newRow("credentials") << L {"https://a.example.com"} << true << ORIGIN << QByteArray("Allow-Credentials: true|" + ok);
    QTest::newRow("port") << L {"http://localhost:5173"} << false << QByteArray("http://localhost:5173") << QByteArray("Allow-Origin: http://localhost:5173|Vary: Origin");

    QTest::newRow("no origin") << L {"https://a.example.com"} << true << QByteArray() << vary;
    QTest::newRow("other") << L {"https://a.example.com"} << true << QByteArray("https://b.example.com") << vary;
    QTest::newRow("other scheme") << L {"https://a.example.com"} << true << QByteArray("http://a.example.com") << vary;
    QTest::newRow("other port") << L {"https://a.example.com"} << true << QByteArray("https://a.example.com:8443") << vary;
    QTest::newRow("prefix") << L {"https://a.example.com"} << true << QByteArray("https://a.example.com.evil.com") << vary;
    QTest::newRow("suffix") << L {"https://a.example.com"} << true << QByteArray("https://evil-a.example.com") << vary;
    QTest::newRow("null") << L {"https://a.example.com"} << true << QByteArray("null") << vary;

    // Can't be specified
    QTest::newRow("null specified") << L {"null", "http://b"} << true << QByteArray("null") << vary;
    QTest::newRow("path specified") << L {"https://a.example.com/", "http://b"} << true << ORIGIN << vary;
    QTest::newRow("wildcard specified") << L {"https://*.example.com", "http://b"} << true << ORIGIN << vary;
    QTest::newRow("only invalid ones") << L {"a.example.com"} << true << ORIGIN << QByteArray();

    QTest::newRow("any") << L {"*"} << false << ORIGIN << any;
    QTest::newRow("any, null") << L {"*"} << false << QByteArray("null") << any;
    QTest::newRow("any, no origin") << L {"*"} << false << QByteArray() << any;
    QTest::newRow("any, credentials") << L {"*"} << true << ORIGIN << any;
    QTest::newRow("any in the list, credentials") << L {"https://a.example.com", "*"} << true << ORIGIN << any;
}


void TestCors::policy()
{
    QFETCH(QStringList, origins);
    QFETCH(bool, credentials);
    QFETCH(QByteArray, origin);
    QFETCH(QByteArray, result);

    const THttpRequestHeader request("GET / HTTP/1.1\r\nHost: x\r\n" + (origin.isEmpty() ? QByteArray() : "Origin: " + origin + "\r\n") + "\r\n");
    THttpResponseHeader response;
    TCorsPolicy(origins, {}, {}, credentials, 0).setHeaders(request, response);
    QCOMPARE(corsHeaders(response.toByteArray()), result);
}


void TestCors::response_data()
{
    QTest::addColumn<int>("port");
    QTest::addColumn<QByteArray>("request");
    QTest::addColumn<QByteArray>("origin");
    QTest::addColumn<int>("status");
    QTest::addColumn<QByteArray>("result");
    QTest::addColumn<bool>("called");  // the action

    const QByteArray ok = "Allow-Credentials: true|Allow-Origin: https://a.example.com|Expose-Headers: Location, X-Total|Vary: Origin";
    const QByteArray vary = "Vary: Origin";
    const QByteArray preflight = "\r\nAccess-Control-Request-Method: PUT";
    auto preflightOk = [](const QByteArray &methods) {
        return QByteArray("Allow-Credentials: true|Allow-Headers: Content-Type, X-Token|Allow-Methods: " + methods
            + "|Allow-Origin: https://a.example.com|Max-Age: 60|Vary: Origin");
    };
    const QByteArray all = "GET, HEAD, POST, PUT, PATCH, DELETE, QUERY";

    for (int port : {threadPort, uringPort}) {
        auto row = [port](const char *name) -> QTestData & {
            return QTest::newRow(qPrintable(QString(port == threadPort ? "thread, " : "uring, ") + name)) << port;
        };
        row("action") << QByteArray("GET /test/index") << ORIGIN << 200 << ok << true;
        row("other origin") << QByteArray("GET /test/index") << QByteArray("https://b.example.com") << 200 << vary << true;
        row("no origin") << QByteArray("GET /test/index") << QByteArray() << 200 << vary << true;
        row("flushResponse()") << QByteArray("GET /test/flush") << ORIGIN << 200 << ok << true;
        row("set by the action") << QByteArray("GET /test/own") << ORIGIN << 200 << QByteArray("Allow-Origin: https://own.example.com|Vary: Origin") << true;
        row("exception") << QByteArray("GET /test/error") << ORIGIN << 500 << ok << true;
        row("not found") << QByteArray("GET /notfound") << ORIGIN << 404 << ok << false;
        row("method not allowed") << QByteArray("DELETE /api/items") << ORIGIN << 405 << ok << false;
        row("static file") << QByteArray("GET /a.txt") << ORIGIN << 200 << ok << false;
        row("HEAD") << QByteArray("HEAD /a.txt") << ORIGIN << 200 << ok << false;

        row("preflight") << QByteArray("OPTIONS /api/items HTTP/1.1" + preflight + "\r\nX:") << ORIGIN << 204 << preflightOk("GET, HEAD, PUT, OPTIONS") << false;
        row("preflight, route of OPTIONS") << QByteArray("OPTIONS /api/custom HTTP/1.1" + preflight + "\r\nX:") << ORIGIN << 204 << preflightOk("OPTIONS, DELETE") << false;
        row("preflight, default routing") << QByteArray("OPTIONS /test/index HTTP/1.1" + preflight + "\r\nX:") << ORIGIN << 204 << preflightOk(all) << false;
        row("preflight, static file") << QByteArray("OPTIONS /a.txt HTTP/1.1" + preflight + "\r\nX:") << ORIGIN << 204 << preflightOk(all) << false;
        row("preflight, other origin") << QByteArray("OPTIONS /api/items HTTP/1.1" + preflight + "\r\nX:") << QByteArray("https://b.example.com") << 204 << vary << false;

        // Not a preflight request
        row("OPTIONS") << QByteArray("OPTIONS /api/custom") << ORIGIN << 200 << ok << true;
        row("OPTIONS without Origin") << QByteArray("OPTIONS /api/custom HTTP/1.1" + preflight + "\r\nX:") << QByteArray() << 200 << vary << true;
    }
}


void TestCors::response()
{
    QFETCH(int, port);
    QFETCH(QByteArray, request);
    QFETCH(QByteArray, origin);
    QFETCH(int, status);
    QFETCH(QByteArray, result);
    QFETCH(bool, called);

    serverPort = port;
    calledCount = 0;
    Client client;
    client.send(request + " HTTP/1.1\r\nHost: x\r\n" + (origin.isEmpty() ? QByteArray() : "Origin: " + origin + "\r\n") + "\r\n");
    auto res = client.receive(0, !request.startsWith("HEAD"));
    QCOMPARE(res.status, status);
    QCOMPARE(corsHeaders(res.header), result);
    QCOMPARE(calledCount > 0, called);
}


void TestCors::csrf_data()
{
    QTest::addColumn<int>("port");
    QTest::newRow("thread") << threadPort;
    QTest::newRow("uring") << uringPort;
}


// An allowed origin isn't exempt from the CSRF protection
void TestCors::csrf()
{
    QFETCH(int, port);

    serverPort = port;
    calledCount = 0;
    Client client;
    client.send("POST /test/index HTTP/1.1\r\nHost: x\r\nOrigin: " + ORIGIN + "\r\nContent-Length: 0\r\n\r\n");
    auto res = client.receive();
    QCOMPARE(res.status, 403);
    QVERIFY(res.header.contains("\r\nAccess-Control-Allow-Origin: " + ORIGIN + "\r\n"));
    QCOMPARE(calledCount.load(), 0);
}


static int listenPort(int &port)
{
    int sd = TApplicationServerBase::nativeListen(QHostAddress::LocalHost, 0);
    sockaddr_in addr {};
    socklen_t len = sizeof(addr);
    if (sd > 0 && ::getsockname(sd, (sockaddr *)&addr, &len) == 0) {
        port = ntohs(addr.sin_port);
    }
    return sd;
}


static bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}


int main(int argc, char *argv[])
{
    // An application root in a temporary directory
    QTemporaryDir root;
    if (!root.isValid() || !QDir(root.path()).mkpath("config") || !QDir(root.path()).mkpath("public")) {
        return 1;
    }
    // One is quoted and the other isn't, since they are read in different ways
    bool written = writeFile(root.filePath("config/application.ini"),
        "ListenPort=8800\nMultiProcessingModule=thread\nMPM.thread.MaxAppServers=1\nMPM.thread.MaxThreadsPerAppServer=4\n"
        "EnableCsrfProtectionModule=true\nHttpKeepAliveTimeout=5\n"
        "Session.Name=TFSESSION\nSession.StoreType=file\nSession.GcMaxLifeTime=1800\nSession.CookiePath=/\n"
        "Session.Secret=DqLKxhbDQ34JOLByfPlPjOrOCA9w1K\n"
        "Cors.AllowedOrigins=http://localhost:5173, https://a.example.com\nCors.AllowedHeaders=\"Content-Type, X-Token\"\n"
        "Cors.ExposedHeaders=Location, X-Total\nCors.AllowCredentials=true\nCors.MaxAge=60\n");
    written &= writeFile(root.filePath("config/routes.cfg"),
        "get /api/items Test.index\nput /api/items Test.index\noptions /api/custom Test.index\ndelete /api/custom Test.index\n");
    written &= writeFile(root.filePath("public/a.txt"), "a");
    if (!written) {
        return 1;
    }

    QByteArray path = root.path().toLocal8Bit();
    char *args[] = {argv[0], path.data(), nullptr};
    int count = 2;
    TWebApplication app(count, args);
    Tf::setupSystemLogger(new TStdErrSystemLogger);
    Tf::setupAppLoggers();
    app.setDatabaseEnvironment("test");

    auto *thread = TThreadApplicationServer::instance(listenPort(threadPort));
    auto *uring = TUringServer::instance(listenPort(uringPort));
    if (!thread->start(false) || !uring->start(false)) {
        return 1;
    }

    TestCors test;
    int ret = QTest::qExec(&test, argc, argv);
    thread->stop();
    uring->stop();
    return ret;
}

#include "main.moc"

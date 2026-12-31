//
// Tests of TThreadApplicationServer. A server runs in this process and clients access it by raw sockets.
//
#include <TfTest/TfTest>
#include "tthreadapplicationserver.h"
#include "../common/client.h"
#include "../common/bearertoken.h"
#include "../common/exceptions.h"
#include "../common/invalidrequest.h"
#include "../common/methods.h"
#include "../common/problemdetails.h"
#include <TActionController>
#include <THttpRequest>
#include <QDir>
#include <QFile>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

static const QString RemoveFile = QDir::tempPath() + "/tf_threadserver_autoremove";


class ApplicationController : public TActionController {
    Q_OBJECT
public:
    bool sessionEnabled() const override { return false; }
    bool csrfProtectionEnabled() const override { return false; }
};
T_DEFINE_CONTROLLER(ApplicationController)


class TestController : public ApplicationController {
    Q_OBJECT
public slots:
    void echo() { renderText("[" + httpRequest().queryItemValue("s") + "]"); }
    void nocontent()
    {
        setStatusCode(Tf::StatusCode::NoContent);
        renderText("ignored");
    }
    void body()
    {
        QIODevice *body = httpRequest().rawBody();
        const bool opened = body && (body->isOpen() || body->open(QIODevice::ReadOnly));
        sendData("[" + (opened ? body->readAll() : QByteArray()) + "]", "text/plain");
    }
    void data() { sendData(QByteArray(httpRequest().queryItemValue("s").toInt(), 'a'), "application/octet-stream"); }
    void removed()
    {
        QFile file(RemoveFile);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(QByteArray(100000, 'r'));
            file.close();
        }
        sendFile(RemoveFile, "application/octet-stream", QString(), true);
    }
    void flush()
    {
        renderText("flushed");
        flushResponse();
    }
    void bearer()
    {
        if (httpRequest().bearerToken() == "valid") {
            renderText("ok");
        } else if (httpRequest().hasQueryItem("realm")) {
            renderUnauthorized(httpRequest().queryItemValue("realm").toLatin1());
        } else {
            renderUnauthorized();
        }
    }
    void forbidden() { renderErrorResponse(Tf::StatusCode::Forbidden); }
    void param(const QString &arg) { renderText("[" + arg + "]"); }
    void problem()
    {
        if (httpRequest().hasQueryItem("rendered")) {
            renderText("rendered");
        }
        setStatusCode((Tf::StatusCode)httpRequest().queryItemValue("s", "200").toInt());
        const bool res = renderProblemDetails(httpRequest().jsonData().object());
        httpResponse().header().setRawHeader("X-Result", res ? "true" : "false");
    }
    void exception()
    {
        const QByteArray type = httpRequest().queryItemValue("s").toLatin1();
        if (type.startsWith("rendered") || type.startsWith("flushed") || type.startsWith("filter")) {
            renderText("rendered");
        }
        if (type.startsWith("flushed")) {
            flushResponse();
        }
        if (!type.contains("filter")) {
            throwException(type);
        }
    }

protected:
    void postFilter() override
    {
        const QByteArray type = httpRequest().queryItemValue("s").toLatin1();
        if (type.contains("filter")) {
            throwException(type);
        }
    }
};
T_DEFINE_CONTROLLER(TestController)


static QByteArray fileData(int size)
{
    QByteArray data(size, Qt::Uninitialized);
    for (int i = 0; i < size; i++) {
        data[i] = (char)(i * 7 + (i >> 13));
    }
    return data;
}


class TestThreadServer : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void keepAlive();
    void connectionClose_data();
    void connectionClose();
    void flushResponse();
    void exceptions_data();
    void exceptions();
    void acceptHeader_data();
    void acceptHeader();
    void problemDetails_data();
    void problemDetails();
    void renderProblemDetails_data();
    void renderProblemDetails();
    void bearerToken_data();
    void bearerToken();
    void requestBody_data();
    void requestBody();
    void ambiguousRequest_data();
    void ambiguousRequest();
    void smuggling();
    void pipeline_data();
    void pipeline();
    void emptyLines();
    void rejectedWhileSending_data();
    void rejectedWhileSending();
    void responseBody();
    void staticFiles();
    void methods_data();
    void methods();
    void slowReceiver();
    void disconnectWhileSending();
    void autoRemove();
    void concurrent();

private:
    const QList<int> _sizes {0, 1, 1407, 1408, 1409, 65535, 65536, 65537, 1048577, 8388608};
};


void TestThreadServer::initTestCase()
{
    QDir().mkpath("public");
    for (int size : _sizes) {
        QFile file(QString("public/f%1.bin").arg(size));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(fileData(size));
    }
}


void TestThreadServer::cleanupTestCase()
{
    for (int size : _sizes) {
        QFile::remove(QString("public/f%1.bin").arg(size));
    }
    QDir().rmdir("public");
}


void TestThreadServer::keepAlive()
{
    Client client;
    for (int i = 0; i < 100; i++) {
        const QByteArray str = QByteArray::number(i);
        auto res = client.get("/test/echo?s=" + str);
        QCOMPARE(res.status, 200);
        QCOMPARE(res.body, "[" + str + "]");
        QVERIFY(res.header.contains("Connection: Keep-Alive\r\n"));
    }
}


void TestThreadServer::connectionClose_data()
{
    QTest::addColumn<QByteArray>("version");
    QTest::addColumn<QByteArray>("connection");
    QTest::addColumn<bool>("closed");
    QTest::newRow("1.1") << QByteArray("1.1") << QByteArray() << false;
    QTest::newRow("1.1 keep-alive") << QByteArray("1.1") << QByteArray("Connection: keep-alive\r\n") << false;
    QTest::newRow("1.1 close") << QByteArray("1.1") << QByteArray("Connection: close\r\n") << true;
    QTest::newRow("1.1 Close") << QByteArray("1.1") << QByteArray("Connection: Close\r\n") << true;
    QTest::newRow("1.0") << QByteArray("1.0") << QByteArray() << true;
    QTest::newRow("1.0 keep-alive") << QByteArray("1.0") << QByteArray("Connection: Keep-Alive\r\n") << false;
}


void TestThreadServer::connectionClose()
{
    QFETCH(QByteArray, version);
    QFETCH(QByteArray, connection);
    QFETCH(bool, closed);

    for (const char *path : {"/test/echo?s=a", "/f1409.bin", "/notfound"}) {
        Client client;
        client.send(QByteArray("GET ") + path + " HTTP/" + version + "\r\nHost: x\r\n" + connection + "\r\n");
        auto res = client.receive();
        QVERIFY(res.status > 0);
        QVERIFY2(res.header.contains(closed ? "Connection: close\r\n" : "Connection: Keep-Alive\r\n"), res.header.data());
        if (closed) {
            QVERIFY(client.isClosed());
        } else {
            QCOMPARE(client.get("/test/echo?s=b").body, "[b]");
        }
    }
}


void TestThreadServer::flushResponse()
{
    Client client;
    auto res = client.get("/test/flush");
    QCOMPARE(res.body, "flushed");
    QVERIFY(res.header.contains("Connection: close\r\n"));
    QVERIFY(client.isClosed());
}


void TestThreadServer::exceptions_data()
{
    addExceptions();
}


void TestThreadServer::exceptions()
{
    checkException();
}


void TestThreadServer::acceptHeader_data()
{
    addAcceptHeaders();
}


void TestThreadServer::acceptHeader()
{
    checkAccept();
}


void TestThreadServer::problemDetails_data()
{
    addProblems();
}


void TestThreadServer::problemDetails()
{
    checkProblem();
}


void TestThreadServer::renderProblemDetails_data()
{
    addRenderProblems();
}


void TestThreadServer::renderProblemDetails()
{
    checkRenderProblem();
}


void TestThreadServer::bearerToken_data()
{
    addBearerTokens();
}


void TestThreadServer::bearerToken()
{
    checkBearerToken();
}


void TestThreadServer::requestBody_data()
{
    QTest::addColumn<QByteArray>("header");
    QTest::addColumn<QByteArray>("body");
    QTest::newRow("no length") << QByteArray() << QByteArray();
    QTest::newRow("0") << QByteArray("Content-Length: 0\r\n") << QByteArray();
    QTest::newRow("1") << QByteArray("Content-Length: 1\r\n") << QByteArray("a");
    QTest::newRow("spaces") << QByteArray("content-length:  \t0003 \r\n") << QByteArray("abc");
    QTest::newRow("file") << QByteArray("Content-Length: 3000000\r\n") << QByteArray(3000000, 'a');
}


void TestThreadServer::requestBody()
{
    QFETCH(QByteArray, header);
    QFETCH(QByteArray, body);

    Client client;
    for (int i = 0; i < 2; i++) {
        client.send("POST /test/body HTTP/1.1\r\nHost: x\r\n" + header + "\r\n" + body);
        auto res = client.receive();
        QCOMPARE(res.status, 200);
        QVERIFY(res.body == "[" + body + "]");
    }
}


void TestThreadServer::ambiguousRequest_data()
{
    QTest::addColumn<QByteArray>("request");
    QTest::addColumn<int>("status");
    addAmbiguousRequests();
}


void TestThreadServer::ambiguousRequest()
{
    QFETCH(QByteArray, request);
    QFETCH(int, status);

    Client client;
    client.send(request);
    QCOMPARE(client.receive().status, status);
    QVERIFY(client.isClosed());
}


// The body of a request must not be handled as another request
void TestThreadServer::smuggling()
{
    Client client;
    client.send("POST /test/echo?s=first HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n");
    Tf::msleep(200);
    client.send("GET /test/echo?s=smuggled HTTP/1.1\r\nHost: x\r\n\r\n");
    QCOMPARE(client.receive().status, 501);
    QVERIFY(client.receive().body != "[smuggled]");
}


void TestThreadServer::pipeline_data()
{
    QTest::addColumn<QByteArray>("header");
    QTest::addColumn<QByteArray>("body");
    QTest::addColumn<int>("count");
    QTest::addColumn<int>("unit");  // Size to send at a time, 0 for all

    const QByteArray multipart = "Content-Type: multipart/form-data; boundary=x\r\n";
    const QByteArray form = "--x\r\nContent-Disposition: form-data; name=\"a\"\r\n\r\n1\r\n--x--\r\n";
    QTest::newRow("no body") << QByteArray() << QByteArray() << 500 << 0;
    QTest::newRow("no body, divided") << QByteArray() << QByteArray() << 50 << 100;
    QTest::newRow("memory") << QByteArray() << QByteArray("a\r\n\r\nb") << 500 << 0;
    QTest::newRow("memory, divided") << QByteArray() << QByteArray("a\r\n\r\nb") << 50 << 100;
    QTest::newRow("memory, large") << QByteArray() << QByteArray(100000, 'a') << 10 << 0;
    QTest::newRow("multipart file") << multipart << form << 100 << 0;
    QTest::newRow("multipart file, divided") << multipart << form << 20 << 100;
    QTest::newRow("file") << QByteArray() << QByteArray(5000000, 'a') << 2 << 0;
}


// Sends the next requests without waiting for the response
void TestThreadServer::pipeline()
{
    QFETCH(QByteArray, header);
    QFETCH(QByteArray, body);
    QFETCH(int, count);
    QFETCH(int, unit);

    QByteArray reqs;
    for (int i = 0; i < count; i++) {
        reqs += "POST /test/" + QByteArray(header.isEmpty() ? "body" : "echo?s=form") + " HTTP/1.1\r\nHost: x\r\n" + header
            + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
        reqs += "GET /test/echo?s=" + QByteArray::number(i) + " HTTP/1.1\r\nHost: x\r\n\r\n";
    }

    Client client;
    std::jthread sender([&]() {
        for (int i = 0; i < reqs.size(); i += unit) {
            client.send(unit > 0 ? reqs.mid(i, unit) : reqs);
            if (unit <= 0) {
                break;
            }
            Tf::msleep(1);
        }
    });
    for (int i = 0; i < count; i++) {
        QVERIFY(client.receive().body == "[" + (header.isEmpty() ? body : QByteArray("form")) + "]");
        QCOMPARE(client.receive().body, "[" + QByteArray::number(i) + "]");
    }
}


// Empty lines before a request, which some clients send after a body, are ignored
void TestThreadServer::emptyLines()
{
    const QByteArray post = "POST /test/body HTTP/1.1\r\nHost: x\r\nContent-Length: 3\r\n\r\nabc";
    const QByteArray get = "GET /test/echo?s=a HTTP/1.1\r\nHost: x\r\n\r\n";

    for (const char *lines : {"\r\n", "\r\n\r\n", "\r\n\r\n\r\n"}) {
        Client client;
        // At the same time
        client.send(lines + post + lines + get + lines);
        QCOMPARE(client.receive().body, "[abc]");
        QCOMPARE(client.receive().body, "[a]");
        // Separately
        client.send(post + lines);
        QCOMPARE(client.receive().body, "[abc]");
        Tf::msleep(50);
        client.send(get);
        QCOMPARE(client.receive().body, "[a]");
        // Byte by byte
        for (char c : lines + get) {
            client.send(QByteArray(1, c));
            Tf::msleep(1);
        }
        QCOMPARE(client.receive().body, "[a]");
    }
}


void TestThreadServer::rejectedWhileSending_data()
{
    QTest::addColumn<QByteArray>("request");
    QTest::addColumn<int>("status");
    const QByteArray post = "POST /test/body HTTP/1.1\r\nHost: x\r\n";
    QTest::newRow("too large header") << "GET / HTTP/1.1\r\nX: " + QByteArray(40000, 'a') << 431;
    QTest::newRow("very large header") << "GET / HTTP/1.1\r\nX: " + QByteArray(3000000, 'a') + "\r\n\r\n" << 431;
    QTest::newRow("too large body") << post + "Content-Length: 9000000\r\n\r\n" + QByteArray(9000000, 'a') << 413;
    QTest::newRow("chunked") << post + "Transfer-Encoding: chunked\r\n\r\n" + QByteArray(3000000, 'a') << 501;
}


// The client must receive the error response, though the server doesn't read the entire request
void TestThreadServer::rejectedWhileSending()
{
    QFETCH(QByteArray, request);
    QFETCH(int, status);

    for (int i = 0; i < 5; i++) {
        Client client;
        QVERIFY(client.send(request));
        QCOMPARE(client.receive().status, status);
        QVERIFY(client.isClosed());
    }
}


void TestThreadServer::responseBody()
{
    Client client;
    for (int size : {1, 1408, 65536, 65537, 20 * 1024 * 1024}) {
        auto res = client.get("/test/data?s=" + QByteArray::number(size));
        QCOMPARE(res.status, 200);
        QVERIFY(res.body == QByteArray(size, 'a'));
    }
}


void TestThreadServer::methods_data()
{
    addMethods();
}


void TestThreadServer::methods()
{
    checkMethod();
}


void TestThreadServer::staticFiles()
{
    Client client;
    for (int size : _sizes) {
        auto res = client.get("/f" + QByteArray::number(size) + ".bin");
        QCOMPARE(res.status, 200);
        QCOMPARE(res.body.size(), size);
        QVERIFY(res.body == fileData(size));
    }
}


// The socket buffer of the server becomes full
void TestThreadServer::slowReceiver()
{
    for (const char *path : {"/f8388608.bin", "/test/data?s=8388608"}) {
        Client client(4096);
        client.send(QByteArray("GET ") + path + " HTTP/1.1\r\nHost: x\r\n\r\n");
        Tf::msleep(500);
        auto res = client.receive();
        QCOMPARE(res.status, 200);
        QVERIFY(res.body == (path[1] == 'f' ? fileData(8388608) : QByteArray(8388608, 'a')));
        QCOMPARE(client.get("/test/echo?s=a").body, "[a]");
    }
}


void TestThreadServer::disconnectWhileSending()
{
    // The process must not be terminated by SIGPIPE
    for (int i = 0; i < 40; i++) {  // More than the number of threads
        Client client(4096);
        client.send((i % 2) ? "GET /f8388608.bin HTTP/1.1\r\nHost: x\r\n\r\n" : "GET /test/data?s=8388608 HTTP/1.1\r\nHost: x\r\n\r\n");
        Tf::msleep(5);
    }
    Client client;
    QCOMPARE(client.get("/test/echo?s=a").body, "[a]");
}


void TestThreadServer::autoRemove()
{
    Client client;
    auto res = client.get("/test/removed", "Connection: close\r\n");
    QCOMPARE(res.status, 200);
    QCOMPARE(res.body, QByteArray(100000, 'r'));
    // Removed at the end of the connection
    QTRY_VERIFY(!QFile::exists(RemoveFile));
}


void TestThreadServer::concurrent()
{
    std::atomic<int> errors {0};
    const QByteArray data = fileData(1048577);
    {
        std::vector<std::jthread> threads;
        for (int i = 0; i < 24; i++) {
            threads.emplace_back([&, i]() {
                Client client;
                for (int j = 0; j < 20; j++) {
                    const QByteArray str = QByteArray::number(i * 1000 + j);
                    errors += (client.get("/test/echo?s=" + str).body != "[" + str + "]");
                    errors += (client.get("/f1048577.bin").body != data);
                }
            });
        }
    }
    QCOMPARE(errors.load(), 0);
}


int main(int argc, char *argv[])
{
    TWebApplication app(argc, argv);
    QDir().mkpath("log");
    QFile::remove("log/access.log");
    Tf::setupSystemLogger(new TStdErrSystemLogger);
    Tf::setupAccessLogger();
    Tf::setupAppLoggers();
    app.setDatabaseEnvironment("test");

    int sd = TApplicationServerBase::nativeListen(QHostAddress::LocalHost, 0);
    sockaddr_in addr {};
    socklen_t len = sizeof(addr);
    if (sd <= 0 || ::getsockname(sd, (sockaddr *)&addr, &len) < 0) {
        return 1;
    }
    serverPort = ntohs(addr.sin_port);

    auto *server = TThreadApplicationServer::instance(sd, &app);  // Owned by the app, as in tfserver
    if (!server->start(false)) {
        return 1;
    }

    TestThreadServer test;
    int ret = QTest::qExec(&test, argc, argv);
    server->stop();
    return ret;
}

#include "main.moc"

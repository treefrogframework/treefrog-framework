//
// Tests of TUringServer. A server runs in this process and clients access it by raw sockets.
//
#include <TfTest/TfTest>
#include "turingserver.h"
#include "../common/bearertoken.h"
#include "../common/exceptions.h"
#include "../common/invalidrequest.h"
#include "../common/methods.h"
#include "../common/problemdetails.h"
#include "websocketclient.h"
#include <TActionController>
#include <TWebSocketEndpoint>
#include <THttpUtility>
#include <THttpRequest>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <atomic>
#include <functional>
#include <thread>
#include <vector>

static int listenSocket = 0;
static std::atomic<bool> flushFinished {false};
static const QString RemoveFile = QDir::tempPath() + "/tf_uringserver_autoremove";


class ApplicationController : public TActionController {
    Q_OBJECT
public:
    bool sessionEnabled() const override { return false; }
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
    void publishing()
    {
        publish("topic", httpRequest().queryItemValue("s"));
        renderText("ok");
    }
    void publishingBinary()
    {
        publish("topic", QByteArray::fromHex("00ff80fe") + httpRequest().queryItemValue("s").toLatin1());
        renderText("ok");
    }
    void body()
    {
        QIODevice *body = httpRequest().rawBody();
        sendData(QByteArray::number(body ? body->size() : 0), "text/plain");
    }
    void big() { sendData(QByteArray(20 * 1024 * 1024, 'a'), "application/octet-stream"); }
    void slow()
    {
        Tf::msleep(500);
        renderText("slow");
    }
    void flush()
    {
        flushFinished = false;
        const QByteArray type = httpRequest().queryItemValue("s").toLatin1();
        if (type == "file") {
            QFile file(RemoveFile);
            if (file.open(QIODevice::WriteOnly)) {
                file.write(QByteArray(8000000, 'r'));
                file.close();
            }
            sendFile(RemoveFile, "application/octet-stream", QString(), true);
        } else if (type == "big") {
            sendData(QByteArray(20 * 1024 * 1024, 'a'), "application/octet-stream");
        } else {
            renderText("flushed");
        }
        flushResponse();
        if (type != "short") {
            Tf::msleep(1000);
        }
        flushFinished = true;
        if (type == "error") {
            throw std::runtime_error("test error");
        }
    }
    void error() { throw std::runtime_error("test error"); }
    void removed()
    {
        QFile file(RemoveFile);
        if (file.open(QIODevice::WriteOnly)) {
            const int size = httpRequest().queryItemValue("s").toInt();
            file.write(QByteArray((size > 0) ? size : 100000, 'r'));
            file.close();
        }
        sendFile(RemoveFile, "application/octet-stream", QString(), true);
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


class LoginController : public TActionController {
    Q_OBJECT
public slots:
    void index()
    {
        session().insert("user", "alice");
        renderText("ok");
    }
};
T_DEFINE_CONTROLLER(LoginController)


static std::atomic<int> closedCount {0};  // Number of calls of onClose()
static std::atomic<int> closedCode {0};


class EchoEndpoint : public TWebSocketEndpoint {
    Q_OBJECT
public:
    Q_INVOKABLE EchoEndpoint() { }

protected:
    bool onOpen(const TSession &httpSession) override
    {
        session().insert("user", httpSession.value("user"));
        return true;
    }

    void onClose(int closeCode) override
    {
        closedCode = closeCode;
        closedCount++;
        if (session().value("throw").toBool()) {
            throw RuntimeException("test", __FILE__, __LINE__);
        }
    }

    void onTextReceived(const QString &text) override
    {
        if (text == "user") {
            sendText(session().value("user").toString());
        } else if (text == "count") {
            // The session store of the socket
            const int count = session().value("count").toInt() + 1;
            session().insert("count", count);
            sendText(QString::number(count));
        } else if (text == "close") {
            sendText("bye");
            close(4000);
            sendText("not sent");
        } else if (text == "throw") {
            throw RuntimeException("test", __FILE__, __LINE__);
        } else if (text == "throw int") {
            throw 1;
        } else if (text == "slow") {
            Tf::msleep(300);
            sendText(text);
        } else if (text == "subscribe") {
            subscribe("topic");
            sendText(text);
        } else if (text == "subscribe others") {
            subscribe("topic", false);  // Not receives the messages published by itself
            sendText(text);
        } else if (text == "unsubscribe") {
            unsubscribe("topic");
            sendText(text);
        } else if (text.startsWith("publish ")) {
            publish("topic", text.mid(8));
        } else if (text == "throw on close") {
            session().insert("throw", true);
            sendText(text);
        } else if (text == "send to") {
            sendText(9999, "abc");  // Not supported
            sendText(text);
        } else {
            sendText(text);
        }
    }

    void onBinaryReceived(const QByteArray &binary) override
    {
        if (binary.startsWith("publish ")) {
            publish("topic", binary.mid(8));
        } else {
            sendBinary(binary);
        }
    }
};
T_DEFINE_TYPE(EchoEndpoint)


class GreetingEndpoint : public TWebSocketEndpoint {
    Q_OBJECT
public:
    Q_INVOKABLE GreetingEndpoint() { }

protected:
    bool onOpen(const TSession &) override
    {
        sendText("hello");
        return true;
    }
};
T_DEFINE_TYPE(GreetingEndpoint)


class KeepAliveEndpoint : public TWebSocketEndpoint {
    Q_OBJECT
public:
    Q_INVOKABLE KeepAliveEndpoint() { }

protected:
    int keepAliveInterval() const override { return 1; }
    void onTextReceived(const QString &text) override
    {
        if (text == "stop") {
            startKeepAlive(0);
        }
        sendText(text);
    }
};
T_DEFINE_TYPE(KeepAliveEndpoint)


class RefuseEndpoint : public TWebSocketEndpoint {
    Q_OBJECT
public:
    Q_INVOKABLE RefuseEndpoint() { }

protected:
    bool onOpen(const TSession &) override { return false; }
    void onClose(int) override { closedCount++; }
};
T_DEFINE_TYPE(RefuseEndpoint)


static int fdCount()
{
    return QDir("/proc/self/fd").entryList(QDir::Files | QDir::System | QDir::NoDotAndDotDot).count();
}


static bool waitForFdCount(int count)
{
    for (int i = 0; i < 50 && fdCount() > count; i++) {
        Tf::msleep(100);
    }
    return fdCount() <= count;
}


static QByteArray fileData(int size)
{
    QByteArray data(size, Qt::Uninitialized);
    for (int i = 0; i < size; i++) {
        data[i] = (char)(i * 7 + (i >> 13));
    }
    return data;
}


class TestUringServer : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();
    void keepAlive();
    void notReuseResponse();
    void errorResponse();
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
    void connectionClose_data();
    void connectionClose();
    void largeResponse();
    void staticFiles();
    void methods_data();
    void methods();
    void staticFileLatency();
    void lastModified();
    void autoRemoveSmallFile();
    void slowReceiver();
    void disconnectWhileSending();
    void concurrent();
    void listenBacklog();
    void connectionBurst();
    void autoRemove();
    void requestBody_data();
    void requestBody();
    void pipeline();
    void emptyLines();
    void invalidRequest_data();
    void invalidRequest();
    void leakOfDescriptors();
    void tooManyOpenFiles();
    void accessLog();
    void flushResponse_data();
    void flushResponse();
    void flushAndDisconnect();
    void flushRepeatedly();
    void expectContinue_data();
    void expectContinue();
    void slowHeader();
    void webSocketHandshake();
    void webSocketRefused_data();
    void webSocketRefused();
    void webSocketEcho_data();
    void webSocketEcho();
    void webSocketSession();
    void webSocketFragments();
    void webSocketManyFrames();
    void webSocketClose_data();
    void webSocketClose();
    void webSocketCloseByServer();
    void webSocketCloseNotReplied();
    void webSocketDisconnected();
    void webSocketProtocolError_data();
    void webSocketProtocolError();
    void webSocketException();
    void webSocketSendTo();
    void webSocketKeepAlive();
    void webSocketPublish();
    void webSocketPublishConcurrent();
    void webSocketSubscriberDisconnected();
    void webSocketSlowReceiver();
    void webSocketConcurrent();
    void shutdown();  // Must be the last

private:
    const QList<int> _sizes {0, 1, 3, 4, 5, 1000, 65535, 65536, 65537, 262144, 262145, 1048577, 8388608};
};


void TestUringServer::initTestCase()
{
    QDir().mkpath("public");
    for (int size : _sizes) {
        QFile file(QString("public/f%1.bin").arg(size));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(fileData(size));
    }
}


void TestUringServer::cleanupTestCase()
{
    for (int size : _sizes) {
        QFile::remove(QString("public/f%1.bin").arg(size));
    }
    QDir().rmdir("public");
}


void TestUringServer::keepAlive()
{
    Client client;
    for (int i = 0; i < 100; i++) {
        auto res = client.get("/test/echo?s=" + QByteArray::number(i));
        QCOMPARE(res.status, 200);
        QCOMPARE(res.body, "[" + QByteArray::number(i) + "]");
    }
}


// A response must not be sent again when a next action throws an exception
void TestUringServer::notReuseResponse()
{
    Client client;
    QCOMPARE(client.get("/test/echo?s=alice").body, QByteArray("[alice]"));
    auto res = client.get("/test/error");
    QCOMPARE(res.status, 500);
    QVERIFY(!res.body.contains("alice"));
    QVERIFY(client.isClosed());

    // A file must not be sent after the next response
    Client client2;
    QCOMPARE(client2.get("/f1000.bin").body, fileData(1000));
    QCOMPARE(client2.get("/test/echo?s=bob", "Connection: close\r\n").body, QByteArray("[bob]"));
    QVERIFY(client2.isClosed());
}


void TestUringServer::errorResponse()
{
    Client client;
    auto res = client.get("/test/error");
    QCOMPARE(res.status, 500);
    QVERIFY(res.header.contains("Connection: close"));
    QVERIFY(client.isClosed());
}


void TestUringServer::exceptions_data()
{
    addExceptions();
}


void TestUringServer::exceptions()
{
    checkException();
}


void TestUringServer::acceptHeader_data()
{
    addAcceptHeaders();
}


void TestUringServer::acceptHeader()
{
    checkAccept();
}


void TestUringServer::problemDetails_data()
{
    addProblems();
}


void TestUringServer::problemDetails()
{
    checkProblem();
}


void TestUringServer::renderProblemDetails_data()
{
    addRenderProblems();
}


void TestUringServer::renderProblemDetails()
{
    checkRenderProblem();
}


void TestUringServer::bearerToken_data()
{
    addBearerTokens();
}


void TestUringServer::bearerToken()
{
    checkBearerToken();
}


void TestUringServer::connectionClose_data()
{
    QTest::addColumn<QByteArray>("version");
    QTest::addColumn<QByteArray>("header");
    QTest::addColumn<bool>("close");

    QTest::newRow("1.1") << QByteArray("1.1") << QByteArray() << false;
    QTest::newRow("1.1 close") << QByteArray("1.1") << QByteArray("Connection: close\r\n") << true;
    QTest::newRow("1.0") << QByteArray("1.0") << QByteArray() << true;
    QTest::newRow("1.0 keep-alive") << QByteArray("1.0") << QByteArray("Connection: Keep-Alive\r\n") << false;
}


void TestUringServer::connectionClose()
{
    QFETCH(QByteArray, version);
    QFETCH(QByteArray, header);
    QFETCH(bool, close);

    for (QByteArray path : {"/test/echo?s=a", "/f1000.bin"}) {
        Client client;
        client.send("GET " + path + " HTTP/" + version + "\r\nHost: x\r\n" + header + "\r\n");
        auto res = client.receive();
        QCOMPARE(res.status, 200);
        QVERIFY(res.header.contains(close ? "Connection: close" : "Connection: Keep-Alive"));
        if (close) {
            QVERIFY(client.isClosed());
        } else {
            QCOMPARE(client.get("/test/echo?s=b").body, QByteArray("[b]"));
        }
    }
}


void TestUringServer::largeResponse()
{
    Client client(16 * 1024);
    client.send("GET /test/big HTTP/1.1\r\nHost: x\r\n\r\n");
    Tf::msleep(300);  // Fills the socket buffer
    auto res = client.receive();
    QCOMPARE(res.status, 200);
    QVERIFY(res.body == QByteArray(20 * 1024 * 1024, 'a'));
    QCOMPARE(client.get("/test/echo?s=a").body, QByteArray("[a]"));
}


void TestUringServer::methods_data()
{
    addMethods();
}


void TestUringServer::methods()
{
    checkMethod();
}


void TestUringServer::staticFiles()
{
    Client client;
    for (int i = 0; i < 3; i++) {
        for (int size : _sizes) {
            auto res = client.get("/f" + QByteArray::number(size) + ".bin");
            QCOMPARE(res.status, 200);
            QVERIFY2(res.body == fileData(size), qPrintable(QString::number(size)));
        }
    }
}


// The body must be sent without waiting for an ACK of the header
// The time zone of the test is not UTC, see main()
void TestUringServer::lastModified()
{
    const QDateTime time = QDateTime::fromSecsSinceEpoch(1772675999);  // Thu, 05 Mar 2026 01:59:59 GMT
    QFile file("public/f5.bin");
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.setFileTime(time, QFileDevice::FileModificationTime));
    file.close();

    // Does not depend on the local time zone, even if the time does not exist in it (DST)
    const QByteArray tz = qgetenv("TZ");
    qputenv("TZ", "America/New_York");
    tzset();
    QCOMPARE(THttpUtility::fromHttpDateTimeString("Sun, 08 Mar 2026 02:30:00 GMT").toSecsSinceEpoch(), 1772937000);
    QCOMPARE(THttpUtility::toHttpDateTimeUTCString(QDateTime::fromSecsSinceEpoch(1772937000)), "Sun, 08 Mar 2026 02:30:00 GMT");
    qputenv("TZ", tz);
    tzset();

    Client client;
    auto res = client.get("/f5.bin");
    QCOMPARE(res.status, 200);
    QVERIFY2(res.header.contains("Last-Modified: Thu, 05 Mar 2026 01:59:59 GMT\r\n"), res.header.data());
    const QByteArray date = res.header.mid(res.header.indexOf("\r\nDate: ") + 8, 29);
    const int64_t secs = THttpUtility::fromHttpDateTimeString(date).toSecsSinceEpoch();
    QVERIFY2(std::abs(secs - QDateTime::currentSecsSinceEpoch()) <= 2, date.data());

    QCOMPARE(client.get("/f5.bin", "If-Modified-Since: Thu, 05 Mar 2026 01:59:59 GMT\r\n").status, 304);
    QCOMPARE(client.get("/f5.bin", "If-Modified-Since: Thu, 5 Mar 2026 10:59:59 +0900\r\n").status, 304);  // The old format
    QCOMPARE(client.get("/f5.bin", "If-Modified-Since: Thu, 05 Mar 2026 10:59:59 GMT\r\n").status, 200);
    QCOMPARE(client.get("/f5.bin", "If-Modified-Since: invalid\r\n").status, 200);
}


void TestUringServer::autoRemoveSmallFile()
{
    Client client;
    auto res = client.get("/test/removed?s=100");
    QCOMPARE(res.status, 200);
    QCOMPARE(res.body, QByteArray(100, 'r'));
    QCOMPARE(client.get("/test/echo?s=a").status, 200);
    QVERIFY(!QFile::exists(RemoveFile));
}


void TestUringServer::staticFileLatency()
{
    Client client;
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < 50; i++) {
        QCOMPARE(client.get("/f1000.bin").status, 200);
    }
    QVERIFY2(timer.elapsed() < 1000, qPrintable(QString::number(timer.elapsed())));
}


void TestUringServer::slowReceiver()
{
    Client client(16 * 1024);
    auto res = client.get("/f1048577.bin", QByteArray(), 2);
    QCOMPARE(res.status, 200);
    QVERIFY(res.body == fileData(1048577));
    QCOMPARE(client.get("/test/echo?s=a").body, QByteArray("[a]"));
}


void TestUringServer::disconnectWhileSending()
{
    // The process must not be terminated by SIGPIPE
    for (int i = 0; i < 40; i++) {
        Client client(4096);
        client.send((i % 2) ? "GET /f8388608.bin HTTP/1.1\r\nHost: x\r\n\r\n" : "GET /test/big HTTP/1.1\r\nHost: x\r\n\r\n");
        Tf::msleep(5 + i % 10);
    }
    Client client;
    QCOMPARE(client.get("/test/echo?s=a").body, "[a]");
}


void TestUringServer::concurrent()
{
    std::atomic<int> errors {0};
    const QByteArray data = fileData(1048577);
    {
        std::vector<std::jthread> threads;
        for (int i = 0; i < 24; i++) {
            threads.emplace_back([&, i]() {
                Client client;
                for (int j = 0; j < 20; j++) {
                    QByteArray str = QByteArray::number(i * 1000 + j);
                    errors += (client.get("/test/echo?s=" + str).body != "[" + str + "]");
                    errors += (client.get("/f1048577.bin").body != data);
                }
            });
        }
    }
    QCOMPARE(errors.load(), 0);
}


// The default of QTcpServer is 50, too small for a burst of connections
void TestUringServer::listenBacklog()
{
    QFile file("/proc/sys/net/core/somaxconn");
    QVERIFY(file.open(QIODevice::ReadOnly));
    const int somaxconn = file.readAll().trimmed().toInt();

    tcp_info info {};
    socklen_t len = sizeof(info);
    QCOMPARE(getsockopt(listenSocket, IPPROTO_TCP, TCP_INFO, &info, &len), 0);
    QCOMPARE((int)info.tcpi_sacked, std::min(somaxconn, SOMAXCONN));  // backlog if listening
}


// More connections at a time than the server accepts at once
void TestUringServer::connectionBurst()
{
    std::vector<std::unique_ptr<Client>> clients;
    for (int i = 0; i < 300; i++) {
        clients.push_back(std::make_unique<Client>());
        QVERIFY(clients.back()->isOpen());
    }

    for (int n = 0; n < 3; n++) {
        for (int i = 0; i < (int)clients.size(); i++) {
            clients[i]->send("GET /test/echo?s=" + QByteArray::number(i * 10 + n) + " HTTP/1.1\r\nHost: localhost\r\n\r\n");
        }
        for (int i = 0; i < (int)clients.size(); i++) {
            QCOMPARE(clients[i]->receive().body, "[" + QByteArray::number(i * 10 + n) + "]");
        }
    }
}


void TestUringServer::autoRemove()
{
    Client client;
    auto res = client.get("/test/removed");
    QCOMPARE(res.status, 200);
    QCOMPARE(res.body, QByteArray(100000, 'r'));
    QCOMPARE(client.get("/test/echo?s=a").status, 200);
    QVERIFY(!QFile::exists(RemoveFile));
}


void TestUringServer::requestBody_data()
{
    QTest::addColumn<int>("size");
    for (int size : {0, 1, 16384, 100000, 2 * 1024 * 1024, 2 * 1024 * 1024 + 1, 5000000}) {
        QTest::newRow(qPrintable(QString::number(size))) << size;
    }
}


// Larger ones than 2MB are written to a temporary file
void TestUringServer::requestBody()
{
    QFETCH(int, size);

    Client client;
    QByteArray req = "POST /test/body HTTP/1.1\r\nHost: x\r\nContent-Length: " + QByteArray::number(size) + "\r\n\r\n" + QByteArray(size, 'p');
    client.send(req + req + "GET /test/echo?s=next HTTP/1.1\r\nHost: x\r\n\r\n");
    QCOMPARE(client.receive().body, QByteArray::number(size));
    QCOMPARE(client.receive().body, QByteArray::number(size));
    QCOMPARE(client.receive().body, QByteArray("[next]"));
}


void TestUringServer::pipeline()
{
    Client client;
    QByteArray reqs;
    for (int i = 0; i < 500; i++) {  // Larger than the receive buffer
        reqs += "GET /test/echo?s=" + QByteArray::number(i) + " HTTP/1.1\r\nHost: x\r\n\r\n";
    }
    client.send(reqs);
    for (int i = 0; i < 500; i++) {
        QCOMPARE(client.receive().body, "[" + QByteArray::number(i) + "]");
    }
}


// Empty lines before a request, which some clients send after a body, are ignored
void TestUringServer::emptyLines()
{
    const QByteArray post = "POST /test/body HTTP/1.1\r\nHost: x\r\nContent-Length: 3\r\n\r\nabc";
    const QByteArray get = "GET /test/echo?s=a HTTP/1.1\r\nHost: x\r\n\r\n";

    for (const char *lines : {"\r\n", "\r\n\r\n", "\r\n\r\n\r\n"}) {
        Client client;
        // At the same time
        client.send(lines + post + lines + get + lines);
        QCOMPARE(client.receive().body, "3");
        QCOMPARE(client.receive().body, "[a]");
        // Separately
        client.send(post + lines);
        QCOMPARE(client.receive().body, "3");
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

    // The connection is idle, so it is closed without the response 408
    Client client;
    client.send(post + "\r\n");
    QCOMPARE(client.receive().body, "3");
    Tf::msleep(5500);  // HttpKeepAliveTimeout is 5
    QVERIFY(client.isClosed());
}


void TestUringServer::invalidRequest_data()
{
    QTest::addColumn<QByteArray>("request");
    QTest::addColumn<int>("status");

    const QByteArray post = "POST /test/body HTTP/1.1\r\nHost: x\r\n";
    QTest::newRow("too large body") << post + "Content-Length: 9000000\r\n\r\n" + QByteArray(3000000, 'a') << 413;
    QTest::newRow("too large header") << "GET / HTTP/1.1\r\nX: " + QByteArray(40000, 'a') << 431;
    addAmbiguousRequests();
}


void TestUringServer::invalidRequest()
{
    QFETCH(QByteArray, request);
    QFETCH(int, status);

    Client client;
    client.send(request);
    QCOMPARE(client.receive().status, status);
    QVERIFY(client.isClosed());
}


void TestUringServer::leakOfDescriptors()
{
    Tf::msleep(500);
    const int count = fdCount();

    for (int i = 0; i < 200; i++) {
        Client client;
        QCOMPARE(client.get("/f1000.bin").status, 200);
    }
    for (int i = 0; i < 20; i++) {
        Client client(16 * 1024);  // Disconnects while receiving
        client.send(i % 2 ? "GET /f8388608.bin HTTP/1.1\r\n\r\n" : "GET /test/big HTTP/1.1\r\n\r\n");
        Tf::msleep(10);
    }
    QVERIFY2(waitForFdCount(count), qPrintable(QString("%1 -> %2").arg(count).arg(fdCount())));
}


void TestUringServer::tooManyOpenFiles()
{
    const int count = fdCount();
    rlimit org;
    QCOMPARE(getrlimit(RLIMIT_NOFILE, &org), 0);
    rlimit lim = org;
    lim.rlim_cur = count + 20;
    QCOMPARE(setrlimit(RLIMIT_NOFILE, &lim), 0);
    {
        std::vector<std::unique_ptr<Client>> clients;
        for (int i = 0; i < 30; i++) {
            clients.push_back(std::make_unique<Client>());
            if (clients.back()->isOpen()) {
                clients.back()->send("G");  // for TCP_DEFER_ACCEPT
            }
            Tf::msleep(5);
        }
        Tf::msleep(300);
    }
    setrlimit(RLIMIT_NOFILE, &org);

    QCOMPARE(Client().get("/test/echo?s=a").body, QByteArray("[a]"));
    QVERIFY(waitForFdCount(count));
}


void TestUringServer::accessLog()
{
    Client client;
    auto res = client.get("/f1000.bin?accesslog");
    QCOMPARE(res.status, 200);
    const auto bytes = QByteArray::number(res.header.size() + 2 + res.body.size());

    QByteArray line;
    for (int i = 0; i < 30 && line.isEmpty(); i++) {
        Tf::msleep(100);
        QFile file("log/access.log");
        QVERIFY(file.open(QIODevice::ReadOnly));
        for (auto &l : file.readAll().split('\n')) {
            if (l.contains("?accesslog")) {
                line = l;
            }
        }
    }
    QVERIFY2(line.endsWith(" 200 " + bytes), line.data());
}


void TestUringServer::flushResponse_data()
{
    QTest::addColumn<QByteArray>("type");
    QTest::addColumn<QByteArray>("body");

    QTest::newRow("text") << QByteArray("text") << QByteArray("flushed");
    QTest::newRow("big") << QByteArray("big") << QByteArray(20 * 1024 * 1024, 'a');
    QTest::newRow("file") << QByteArray("file") << QByteArray(8000000, 'r');
    QTest::newRow("error") << QByteArray("error") << QByteArray("flushed");
}


// The response must be sent before the action finishes
void TestUringServer::flushResponse()
{
    QFETCH(QByteArray, type);
    QFETCH(QByteArray, body);

    Client client;
    auto res = client.get("/test/flush?s=" + type);
    QCOMPARE(res.status, 200);
    QVERIFY(res.body == body);
    QVERIFY(res.header.contains("Connection: close"));
    QVERIFY(client.isClosed(500));  // without a second response
    QVERIFY(!flushFinished);

    Tf::msleep(1200);
    QVERIFY(flushFinished);
    QVERIFY(!QFile::exists(RemoveFile));

    QFile file("log/access.log");
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll().count("/test/flush?s=" + type + " "), 1);
}


// The connection must be alive until the action finishes
void TestUringServer::flushAndDisconnect()
{
    const int count = fdCount();
    for (int i = 0; i < 4; i++) {
        Client client(16 * 1024);
        client.send("GET /test/flush?s=big HTTP/1.1\r\nHost: x\r\n\r\n");
        Tf::msleep(50);
    }
    QVERIFY(waitForFdCount(count));
    QCOMPARE(Client().get("/test/echo?s=a").body, QByteArray("[a]"));
}


// The action finishes around the end of the sending
void TestUringServer::flushRepeatedly()
{
    std::atomic<int> errors {0};
    {
        std::vector<std::jthread> threads;
        for (int i = 0; i < 8; i++) {
            threads.emplace_back([&]() {
                for (int j = 0; j < 200; j++) {
                    errors += (Client().get("/test/flush?s=short").body != "flushed");
                }
            });
        }
    }
    QCOMPARE(errors.load(), 0);
}


void TestUringServer::expectContinue_data()
{
    QTest::addColumn<QByteArray>("version");
    QTest::addColumn<int>("size");
    QTest::addColumn<int>("status");  // of the first response

    QTest::newRow("small") << QByteArray("1.1") << 10 << 100;
    QTest::newRow("large") << QByteArray("1.1") << 5000000 << 100;
    QTest::newRow("no body") << QByteArray("1.1") << 0 << 200;
    QTest::newRow("too large") << QByteArray("1.1") << 9000000 << 413;
    QTest::newRow("1.0") << QByteArray("1.0") << 10 << 0;
}


void TestUringServer::expectContinue()
{
    QFETCH(QByteArray, version);
    QFETCH(int, size);
    QFETCH(int, status);

    const QByteArray header = "POST /test/body HTTP/" + version + "\r\nHost: x\r\nExpect: 100-continue\r\nContent-Length: " + QByteArray::number(size) + "\r\n\r\n";
    Client client;
    client.send(header);
    if (status > 0) {
        QCOMPARE(client.receive().status, status);
    }
    if (status == 100 || status == 0) {
        client.send(QByteArray(size, 'p'));
        auto res = client.receive();
        QCOMPARE(res.status, 200);
        QCOMPARE(res.body, QByteArray::number(size));
    }

    if (status == 100 && size < 1000) {
        // Not needed if the body has arrived with the header
        client.send(header + QByteArray(size, 'p'));
        QCOMPARE(client.receive().status, 200);
    }
}


// The whole header must be received in the time limit
void TestUringServer::slowHeader()
{
    Client client;
    QElapsedTimer timer;
    timer.start();
    client.send("GET /test/echo?s=a HTTP/1.1\r\n");
    for (int i = 0; i < 9; i++) {
        Tf::msleep(1000);
        client.send("a: b\r\n");
    }
    QCOMPARE(client.receive().status, 408);
    QVERIFY(client.isClosed());
    QVERIFY2(timer.elapsed() < 12000, qPrintable(QString::number(timer.elapsed())));
}


static void resetClosedCount()
{
    Tf::msleep(300);  // For the sockets of the previous tests
    closedCount = 0;
}


static bool waitForClosedCount(int count)
{
    for (int i = 0; i < 50 && closedCount < count; i++) {
        Tf::msleep(20);
    }
    Tf::msleep(50);  // Must not be called twice
    return closedCount == count;
}


void TestUringServer::webSocketHandshake()
{
    WebSocketClient client;
    client.send(WebSocketClient::handshake("/echo"));
    auto res = client.receive();
    QCOMPARE(res.status, 101);
    QVERIFY(res.header.contains("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n"));
    QCOMPARE(client.echo("abc"), QByteArray("abc"));

    // Frames arrive with the header
    WebSocketClient client2;
    client2.send(WebSocketClient::handshake("/echo") + WebSocketClient::frame(WebSocketClient::Text, "first"));
    QCOMPARE(client2.receive().status, 101);
    QCOMPARE(client2.receiveMessage().payload, QByteArray("first"));

    // The endpoint sends in onOpen()
    WebSocketClient client3;
    QVERIFY(client3.open("/greeting"));
    QCOMPARE(client3.receiveMessage().payload, QByteArray("hello"));

    // After a HTTP request in the same connection
    WebSocketClient client4;
    QCOMPARE(client4.get("/test/echo?s=a").body, QByteArray("[a]"));
    QVERIFY(client4.open("/echo"));
    QCOMPARE(client4.echo("abc"), QByteArray("abc"));
}


void TestUringServer::webSocketRefused_data()
{
    QTest::addColumn<QByteArray>("request");
    QTest::addColumn<int>("status");

    QTest::newRow("onOpen") << WebSocketClient::handshake("/refuse") << 0;
    QTest::newRow("unknown") << WebSocketClient::handshake("/unknown") << 0;
    QTest::newRow("no key") << QByteArray("GET /echo HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n") << 400;
}


void TestUringServer::webSocketRefused()
{
    QFETCH(QByteArray, request);
    QFETCH(int, status);

    resetClosedCount();
    WebSocketClient client;
    client.send(request);
    QCOMPARE(client.receive().status, status);
    QVERIFY(client.isClosed());
    Tf::msleep(50);
    QCOMPARE(closedCount.load(), 0);
}


void TestUringServer::webSocketEcho_data()
{
    QTest::addColumn<int>("size");

    for (int size : {1, 125, 126, 65535, 65536, 5000000}) {
        QTest::newRow(qPrintable(QString::number(size))) << size;
    }
}


void TestUringServer::webSocketEcho()
{
    QFETCH(int, size);

    WebSocketClient client;
    QVERIFY(client.open("/echo"));
    for (int i = 0; i < 3; i++) {
        const QByteArray data = fileData(size);
        client.sendFrame(WebSocketClient::Binary, data);
        auto message = client.receiveMessage();
        QCOMPARE(message.opCode, (int)WebSocketClient::Binary);
        QVERIFY(message.payload == data);

        const QByteArray text(size, 'x');
        client.sendFrame(WebSocketClient::Text, text);
        message = client.receiveMessage();
        QCOMPARE(message.opCode, (int)WebSocketClient::Text);
        QVERIFY(message.payload == text);
    }
}


void TestUringServer::webSocketSession()
{
    Client http;
    auto res = http.get("/login/index");
    QCOMPARE(res.status, 200);
    const qsizetype pos = res.header.indexOf("TFSESSION=");
    QVERIFY(pos > 0);
    const QByteArray cookie = res.header.mid(pos, res.header.indexOf(';', pos) - pos);

    WebSocketClient client;
    QVERIFY(client.open("/echo", "Cookie: " + cookie + "\r\n"));
    QCOMPARE(client.echo("user"), QByteArray("alice"));
    QCOMPARE(client.echo("count"), QByteArray("1"));
    QCOMPARE(client.echo("count"), QByteArray("2"));

    WebSocketClient other;
    QVERIFY(other.open("/echo"));
    QCOMPARE(other.echo("user"), QByteArray(""));
    QCOMPARE(other.echo("count"), QByteArray("1"));
}


// Control frames may be injected in the middle of a fragmented message
void TestUringServer::webSocketFragments()
{
    using W = WebSocketClient;
    const QByteArray data = W::frame(W::Text, "abc", false) + W::frame(W::Ping, "p1") + W::frame(W::Continuation, "", false)
        + W::frame(W::Ping, "p2") + W::frame(W::Continuation, "def", false) + W::frame(W::Continuation, "ghi") + W::frame(W::Text, "next");

    for (int unit : {(int)data.size(), 1, 7}) {
        W client;
        QVERIFY(client.open("/echo"));
        int noDelay = 1;
        setsockopt(client.descriptor(), IPPROTO_TCP, TCP_NODELAY, &noDelay, sizeof(noDelay));
        for (int i = 0; i < data.size(); i += unit) {
            client.send(data.mid(i, unit));
            Tf::msleep(1);
        }

        for (auto &payload : {"p1", "p2"}) {
            auto message = client.receiveMessage();
            QCOMPARE(message.opCode, (int)W::Pong);
            QCOMPARE(message.payload, QByteArray(payload));
        }
        for (auto &payload : {"abcdefghi", "next"}) {
            auto message = client.receiveMessage();
            QCOMPARE(message.opCode, (int)W::Text);
            QCOMPARE(message.payload, QByteArray(payload));
        }
    }
}


// The messages must be processed in order
void TestUringServer::webSocketManyFrames()
{
    WebSocketClient client;
    QVERIFY(client.open("/echo"));
    QByteArray data;
    for (int i = 0; i < 5000; i++) {
        data += WebSocketClient::frame(WebSocketClient::Text, QByteArray::number(i));
    }
    std::jthread sender([&]() { client.send(data); });
    for (int i = 0; i < 5000; i++) {
        QCOMPARE(client.receiveMessage().payload, QByteArray::number(i));
    }
}


void TestUringServer::webSocketClose_data()
{
    QTest::addColumn<QByteArray>("payload");
    QTest::addColumn<int>("code");

    QTest::newRow("1000") << WebSocketClient::closePayload(1000) << 1000;
    QTest::newRow("4001") << WebSocketClient::closePayload(4001) + "reason" << 4001;
    QTest::newRow("no code") << QByteArray() << 1001;
}


void TestUringServer::webSocketClose()
{
    QFETCH(QByteArray, payload);
    QFETCH(int, code);

    resetClosedCount();
    WebSocketClient client;
    QVERIFY(client.open("/echo"));
    // The frame after the close frame is ignored
    client.send(WebSocketClient::frame(WebSocketClient::Text, "last") + WebSocketClient::frame(WebSocketClient::Close, payload) + WebSocketClient::frame(WebSocketClient::Text, "ignored"));
    QCOMPARE(client.receiveMessage().payload, QByteArray("last"));
    auto message = client.receiveMessage();
    QCOMPARE(message.opCode, (int)WebSocketClient::Close);
    QCOMPARE(message.code(), code);
    QVERIFY(client.isClosed());
    QVERIFY(waitForClosedCount(1));
    QCOMPARE(closedCode.load(), code);
}


void TestUringServer::webSocketCloseByServer()
{
    resetClosedCount();
    WebSocketClient client;
    QVERIFY(client.open("/echo"));
    QCOMPARE(client.echo("close"), QByteArray("bye"));
    auto message = client.receiveMessage();
    QCOMPARE(message.opCode, (int)WebSocketClient::Close);
    QCOMPARE(message.code(), 4000);
    client.sendFrame(WebSocketClient::Close, message.payload);
    QVERIFY(client.isClosed());
    QVERIFY(waitForClosedCount(1));
    QCOMPARE(closedCode.load(), 4000);
}


void TestUringServer::webSocketCloseNotReplied()
{
    resetClosedCount();
    WebSocketClient client;
    QVERIFY(client.open("/echo"));
    QCOMPARE(client.echo("close"), QByteArray("bye"));
    QCOMPARE(client.receiveMessage().opCode, (int)WebSocketClient::Close);
    QElapsedTimer timer;
    timer.start();
    QVERIFY(client.isClosed(6000));
    QVERIFY2(timer.elapsed() > 2000, qPrintable(QString::number(timer.elapsed())));
    QVERIFY(waitForClosedCount(1));
}


void TestUringServer::webSocketDisconnected()
{
    Tf::msleep(500);
    const int count = fdCount();
    resetClosedCount();

    for (int i = 0; i < 100; i++) {
        WebSocketClient client;
        if (i % 4 == 3) {
            client.send(WebSocketClient::handshake("/echo"));  // Disconnects while opening
            QCOMPARE(client.receive().status, 101);
            continue;
        }
        QVERIFY(client.open("/echo"));
        if (i % 4 == 1) {
            client.send(WebSocketClient::frame(WebSocketClient::Text, "abcdef").left(8));  // Incomplete frame
        } else if (i % 4 == 2) {
            client.sendFrame(WebSocketClient::Binary, QByteArray(1000000, 'a'));  // Disconnects while the server is sending
        }
    }
    QVERIFY2(waitForFdCount(count), qPrintable(QString("%1 -> %2").arg(count).arg(fdCount())));
    QVERIFY2(waitForClosedCount(100), qPrintable(QString::number(closedCount)));
}


void TestUringServer::webSocketProtocolError_data()
{
    using W = WebSocketClient;
    QTest::addColumn<QByteArray>("data");
    QTest::addColumn<bool>("together");  // With the valid frame

    QTest::newRow("continuation") << W::frame(W::Continuation, "abc") << false;
    QTest::newRow("text in fragments") << W::frame(W::Text, "abc", false) + W::frame(W::Text, "def") << true;
    QTest::newRow("length") << QByteArray("\x81\xfe\x00\x01", 4) + "maska" << true;
}


void TestUringServer::webSocketProtocolError()
{
    QFETCH(QByteArray, data);
    QFETCH(bool, together);

    resetClosedCount();
    WebSocketClient client;
    QVERIFY(client.open("/echo"));
    client.send(WebSocketClient::frame(WebSocketClient::Text, "valid") + (together ? data : QByteArray()));
    QCOMPARE(client.receiveMessage().payload, QByteArray("valid"));
    if (!together) {
        client.send(data);
    }
    auto message = client.receiveMessage();
    QCOMPARE(message.opCode, (int)WebSocketClient::Close);
    QCOMPARE(message.code(), 1002);
    QVERIFY(client.isClosed());
    QVERIFY(waitForClosedCount(1));
}


void TestUringServer::webSocketException()
{
    resetClosedCount();
    {
        WebSocketClient client;
        QVERIFY(client.open("/echo"));
        client.sendFrame(WebSocketClient::Text, "throw");
        QCOMPARE(client.echo("abc"), QByteArray("abc"));  // Continues
        client.sendFrame(WebSocketClient::Text, "throw int");
        QVERIFY(client.isClosed());
    }
    QVERIFY(waitForClosedCount(1));

    WebSocketClient client;
    QVERIFY(client.open("/echo"));
    QCOMPARE(client.echo("abc"), QByteArray("abc"));
}


// Must not abort the server
void TestUringServer::webSocketSendTo()
{
    WebSocketClient client;
    QVERIFY(client.open("/echo"));
    QCOMPARE(client.echo("send to"), QByteArray("send to"));
}


// Runs the function while processing the events of the main thread, which delivers
// the published messages
static void runWithEventLoop(std::function<void()> func)
{
    std::atomic<bool> finished {false};
    std::jthread thread([&]() {
        func();
        finished = true;
    });
    while (!finished) {
        QCoreApplication::processEvents();
        Tf::msleep(1);
    }
}


// Sends pings if there is no communication
void TestUringServer::webSocketKeepAlive()
{
    using W = WebSocketClient;
    QList<qint64> idle;
    QList<int> opCodes;
    bool active = true;
    bool pong = true;
    int afterStop = 0;

    runWithEventLoop([&]() {
        W client;
        active &= client.open("/keepalive");
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 2; i++) {
            opCodes << client.receiveMessage().opCode;
            idle << timer.restart();
            client.sendFrame(W::Pong, "");
        }

        // No ping while communicating
        for (int i = 0; i < 8; i++) {
            Tf::msleep(300);
            pong &= (client.echo("a") == "a");
        }
        timer.restart();
        opCodes << client.receiveMessage().opCode;
        idle << timer.elapsed();

        // Not restarted by the communication
        pong &= (client.echo("stop") == "stop");
        pong &= (client.echo("b") == "b");
        timeval tv {2, 500000};
        setsockopt(client.descriptor(), SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        afterStop = client.receiveMessage().opCode;
        pong &= (client.echo("c") == "c");
    });
    QVERIFY(active);
    QVERIFY(pong);
    QCOMPARE(opCodes, QList<int>({W::Ping, W::Ping, W::Ping}));
    for (auto msecs : idle) {
        QVERIFY2(msecs > 800 && msecs < 1500, qPrintable(QString::number(msecs)));
    }
    QCOMPARE(afterStop, (int)W::Disconnected);  // Timed out
}


void TestUringServer::webSocketPublish()
{
    using W = WebSocketClient;
    QByteArrayList a, b, c, d;
    W::Message binary, binary2;
    bool ok = true;

    runWithEventLoop([&]() {
        W subscriber, others, unsubscribed, never;
        for (auto *client : {&subscriber, &others, &unsubscribed, &never}) {
            ok &= client->open("/echo");
        }
        ok &= (subscriber.echo("subscribe") == "subscribe");
        ok &= (subscriber.echo("subscribe") == "subscribe");  // Not delivered twice
        ok &= (others.echo("subscribe others") == "subscribe others");
        ok &= (unsubscribed.echo("subscribe") == "subscribe");
        ok &= (unsubscribed.echo("unsubscribe") == "unsubscribe");

        subscriber.sendFrame(W::Text, "publish 1");
        a << subscriber.receiveMessage().payload;
        b << others.receiveMessage().payload;
        others.sendFrame(W::Text, "publish 2");  // Not received by itself
        a << subscriber.receiveMessage().payload;
        never.sendFrame(W::Binary, "publish 3");
        a << subscriber.receiveMessage().payload;
        binary = others.receiveMessage();
        Client http;
        ok &= (http.get("/test/publishing?s=4").body == "ok");  // By an action
        a << subscriber.receiveMessage().payload;
        b << others.receiveMessage().payload;
        ok &= (http.get("/test/publishingBinary?s=5").body == "ok");
        binary2 = subscriber.receiveMessage();
        ok &= (others.receiveMessage().payload == binary2.payload);

        // No extra message
        a << subscriber.echo("end");
        b << others.echo("end");
        c << unsubscribed.echo("end");
        d << never.echo("end");
    });
    QVERIFY(ok);
    QCOMPARE(a, QByteArrayList({"1", "2", "3", "4", "end"}));
    QCOMPARE(b, QByteArrayList({"1", "4", "end"}));
    QCOMPARE(binary.opCode, (int)W::Binary);
    QCOMPARE(binary.payload, QByteArray("3"));
    QCOMPARE(binary2.opCode, (int)W::Binary);
    QCOMPARE(binary2.payload, QByteArray::fromHex("00ff80fe") + "5");
    QCOMPARE(c, QByteArrayList({"end"}));
    QCOMPARE(d, QByteArrayList({"end"}));
}


void TestUringServer::webSocketPublishConcurrent()
{
    constexpr int CLIENTS = 40, MESSAGES = 25;
    std::atomic<int> valid {0};

    runWithEventLoop([&]() {
        std::vector<std::unique_ptr<WebSocketClient>> clients;
        for (int i = 0; i < CLIENTS; i++) {
            clients.push_back(std::make_unique<WebSocketClient>());
            clients.back()->open("/echo");
            clients.back()->echo("subscribe");
        }
        std::vector<std::jthread> threads;
        for (int i = 0; i < CLIENTS; i++) {
            threads.emplace_back([&, i]() {
                for (int n = 0; n < MESSAGES; n++) {
                    clients[i]->sendFrame(WebSocketClient::Text, "publish " + QByteArray::number(i) + ":" + QByteArray::number(n));
                }
                // Receives all, and the messages of each publisher are in order
                QMap<int, int> next;
                for (int n = 0; n < CLIENTS * MESSAGES; n++) {
                    const auto list = clients[i]->receiveMessage().payload.split(':');
                    valid += (list.size() == 2 && next[list[0].toInt()]++ == list[1].toInt());
                }
            });
        }
    });
    QCOMPARE(valid.load(), CLIENTS * CLIENTS * MESSAGES);
}


// Subscribers leave while messages are being published
void TestUringServer::webSocketSubscriberDisconnected()
{
    runWithEventLoop([]() {
        // libunwind opens a pipe at the first exception of the process
        WebSocketClient client;
        client.open("/echo");
        client.echo("throw on close");
        client.echo("subscribe");
    });
    Tf::msleep(300);
    const int count = fdCount();
    bool ok = true;
    int received = 0;

    runWithEventLoop([&]() {
        std::atomic<bool> stopped {false};
        std::jthread publisher([&]() {
            WebSocketClient client;
            client.open("/echo");
            while (!stopped) {
                client.sendFrame(WebSocketClient::Text, "publish abc");
                Tf::msleep(1);
            }
        });
        for (int i = 0; i < 200; i++) {
            WebSocketClient client;
            ok &= client.open("/echo");
            if (i % 2) {
                ok &= (client.echo("throw on close") == "throw on close");
            }
            ok &= (client.echo("subscribe") == "subscribe");
            received += (client.receiveMessage().payload == "abc");
        }
        stopped = true;
    });
    QVERIFY(ok);
    QCOMPARE(received, 200);
    QVERIFY2(waitForFdCount(count), qPrintable(QString("%1 -> %2").arg(count).arg(fdCount())));
}


void TestUringServer::webSocketSlowReceiver()
{
    WebSocketClient client(16 * 1024);
    QVERIFY(client.open("/echo"));
    const QByteArray data = fileData(3000000);
    std::jthread sender([&]() {
        for (int i = 0; i < 3; i++) {
            client.sendFrame(WebSocketClient::Binary, data);
        }
        client.sendFrame(WebSocketClient::Close, WebSocketClient::closePayload(1000));
    });
    Tf::msleep(1000);
    for (int i = 0; i < 3; i++) {
        QVERIFY(client.receiveMessage().payload == data);
    }
    QCOMPARE(client.receiveMessage().code(), 1000);
    QVERIFY(client.isClosed());
}


void TestUringServer::webSocketConcurrent()
{
    std::atomic<int> count {0};
    std::vector<std::jthread> threads;
    for (int t = 0; t < 8; t++) {
        threads.emplace_back([&count, t]() {
            std::vector<std::unique_ptr<WebSocketClient>> clients;
            for (int i = 0; i < 25; i++) {
                clients.push_back(std::make_unique<WebSocketClient>());
                count += clients.back()->open("/echo");
            }
            for (int n = 0; n < 20; n++) {
                for (size_t i = 0; i < clients.size(); i++) {
                    const QByteArray text = QByteArray::number(t) + "-" + QByteArray::number((int)i) + "-" + QByteArray::number(n);
                    count += (clients[i]->echo(text) == text);
                }
            }
        });
    }
    // HTTP requests at the same time
    Client client;
    for (int i = 0; i < 100; i++) {
        QCOMPARE(client.get("/test/echo?s=a").status, 200);
    }
    threads.clear();
    QCOMPARE(count.load(), 200 + 200 * 20);
}


// The requests in progress must be answered before the server stops
void TestUringServer::shutdown()
{
    Client idle;
    QCOMPARE(idle.get("/test/echo?s=a").status, 200);
    Client partial;
    partial.send("GET / HTT");

    resetClosedCount();
    WebSocketClient webSocket;
    QVERIFY(webSocket.open("/echo"));
    WebSocketClient silent;  // Never replies the close frame
    QVERIFY(silent.open("/echo"));
    WebSocketClient busy;
    QVERIFY(busy.open("/echo"));
    busy.sendFrame(WebSocketClient::Text, "slow");
    Tf::msleep(50);

    std::vector<std::unique_ptr<Client>> clients;
    for (int i = 0; i < 8; i++) {  // More than the number of the threads
        clients.push_back(std::make_unique<Client>());
        clients.back()->send("GET /test/slow HTTP/1.1\r\nHost: x\r\n\r\n");
    }
    Tf::msleep(200);

    std::atomic<int> answered {0};
    std::vector<std::jthread> threads;
    for (auto &client : clients) {
        threads.emplace_back([&answered, &client]() {
            answered += (client->receive().body == "slow" && client->isClosed());
            client->close();
        });
    }
    threads.emplace_back([&]() {
        answered += idle.isClosed() + partial.isClosed();
        idle.close();
        partial.close();
    });

    threads.emplace_back([&]() {
        auto message = webSocket.receiveMessage();
        webSocket.sendFrame(WebSocketClient::Close, message.payload);
        answered += (message.code() == 1001 && webSocket.isClosed(4000));
        webSocket.close();
    });
    threads.emplace_back([&]() { answered += (silent.receiveMessage().code() == 1001 && silent.isClosed(6000)); });
    threads.emplace_back([&]() {
        WebSocketClient::Message message;
        do {
            message = busy.receiveMessage();
        } while (message.opCode == WebSocketClient::Text);
        busy.sendFrame(WebSocketClient::Close, message.payload);
        answered += (message.code() == 1001 && busy.isClosed(4000));
        busy.close();
    });

    QElapsedTimer timer;
    timer.start();
    TUringServer::instance()->stop();
    QVERIFY2(timer.elapsed() < 6000, qPrintable(QString::number(timer.elapsed())));
    threads.clear();
    QCOMPARE(answered.load(), 8 + 2 + 3);
    QCOMPARE(closedCount.load(), 3);
}


int main(int argc, char *argv[])
{
    qputenv("TZ", "Asia/Tokyo");
    TWebApplication app(argc, argv);
    QDir().mkpath("log");
    QFile::remove("log/access.log");
    Tf::setupSystemLogger(new TStdErrSystemLogger);
    Tf::setupAccessLogger();
    Tf::setupAppLoggers();
    app.setDatabaseEnvironment("test");

    int sd = TApplicationServerBase::nativeListen(QHostAddress::LocalHost, 0);
    listenSocket = sd;
    sockaddr_in addr {};
    socklen_t len = sizeof(addr);
    if (sd <= 0 || ::getsockname(sd, (sockaddr *)&addr, &len) < 0) {
        return 1;
    }
    serverPort = ntohs(addr.sin_port);

    auto *server = TUringServer::instance(sd);
    if (!server->start(false)) {
        return 1;
    }

    TestUringServer test;
    int ret = QTest::qExec(&test, argc, argv);
    server->stop();
    return ret;
}

#include "main.moc"

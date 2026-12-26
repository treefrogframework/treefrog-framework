//
// Tests of TUringServer. A server runs in this process and clients access it by raw sockets.
//
#include <TfTest/TfTest>
#include "turingserver.h"
#include <TActionController>
#include <THttpRequest>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <atomic>
#include <thread>
#include <vector>

static int serverPort = 0;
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
            file.write(QByteArray(100000, 'r'));
            file.close();
        }
        sendFile(RemoveFile, "application/octet-stream", QString(), true);
    }
};
T_DEFINE_CONTROLLER(TestController)


struct Response {
    int status {0};  // 0 if disconnected or timed out
    QByteArray header;
    QByteArray body;
};


class Client {
public:
    explicit Client(int rcvbuf = 0)
    {
        _sd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (rcvbuf > 0) {
            setsockopt(_sd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));
        }
        timeval tv {5, 0};
        setsockopt(_sd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        sockaddr_in addr {};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(serverPort);
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (_sd >= 0 && ::connect(_sd, (sockaddr *)&addr, sizeof(addr)) < 0) {
            close();
        }
    }
    ~Client() { close(); }

    bool isOpen() const { return _sd >= 0; }
    void close()
    {
        if (_sd >= 0) {
            ::close(_sd);
        }
        _sd = -1;
    }

    void send(const QByteArray &data)
    {
        for (qsizetype len = 0; len < data.size();) {
            auto n = ::send(_sd, data.data() + len, data.size() - len, MSG_NOSIGNAL);
            if (n <= 0) {
                break;
            }
            len += n;
        }
    }

    Response receive(int delay = 0)
    {
        Response res;
        qsizetype idx;
        while ((idx = _buf.indexOf("\r\n\r\n")) < 0) {
            if (recv() <= 0) {
                return res;
            }
        }
        res.header = _buf.left(idx + 2);
        _buf.remove(0, idx + 4);
        qsizetype pos = res.header.toLower().indexOf("content-length: ");
        qsizetype len = 0;
        if (pos >= 0) {
            pos += 16;
            len = res.header.mid(pos, res.header.indexOf('\r', pos) - pos).toLongLong();
        }
        while (_buf.size() < len) {
            if (delay > 0) {
                Tf::msleep(delay);
            }
            if (recv() <= 0) {
                return res;
            }
        }
        res.body = _buf.left(len);
        _buf.remove(0, len);
        res.status = res.header.mid(9, 3).toInt();
        return res;
    }

    Response get(const QByteArray &path, const QByteArray &header = QByteArray(), int delay = 0)
    {
        send("GET " + path + " HTTP/1.1\r\nHost: x\r\n" + header + "\r\n");
        return receive(delay);
    }

    // Returns true if the server closed the connection in time, without extra data
    bool isClosed(int msecs = 1000)
    {
        QElapsedTimer timer;
        timer.start();
        return _buf.isEmpty() && recv() == 0 && timer.elapsed() < msecs;
    }

private:
    ssize_t recv()
    {
        char tmp[65536];
        auto n = ::recv(_sd, tmp, sizeof(tmp), 0);
        if (n > 0) {
            _buf.append(tmp, n);
        }
        return n;
    }

    int _sd {-1};
    QByteArray _buf;
};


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
    void connectionClose_data();
    void connectionClose();
    void largeResponse();
    void staticFiles();
    void staticFileLatency();
    void slowReceiver();
    void concurrent();
    void listenBacklog();
    void connectionBurst();
    void autoRemove();
    void requestBody_data();
    void requestBody();
    void pipeline();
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
    void shutdown();  // Must be the last

private:
    const QList<int> sizes {0, 1, 3, 4, 5, 1000, 65535, 65536, 65537, 262144, 262145, 1048577, 8388608};
};


void TestUringServer::initTestCase()
{
    QDir().mkpath("public");
    for (int size : sizes) {
        QFile file(QString("public/f%1.bin").arg(size));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(fileData(size));
    }
}


void TestUringServer::cleanupTestCase()
{
    for (int size : sizes) {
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


void TestUringServer::staticFiles()
{
    Client client;
    for (int i = 0; i < 3; i++) {
        for (int size : sizes) {
            auto res = client.get("/f" + QByteArray::number(size) + ".bin");
            QCOMPARE(res.status, 200);
            QVERIFY2(res.body == fileData(size), qPrintable(QString::number(size)));
        }
    }
}


// The body must be sent without waiting for an ACK of the header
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


void TestUringServer::invalidRequest_data()
{
    QTest::addColumn<QByteArray>("request");
    QTest::addColumn<int>("status");

    const QByteArray post = "POST /test/body HTTP/1.1\r\nHost: x\r\n";
    QTest::newRow("too large body") << post + "Content-Length: 9000000\r\n\r\n" + QByteArray(3000000, 'a') << 413;
    QTest::newRow("too large header") << "GET / HTTP/1.1\r\nX: " + QByteArray(40000, 'a') << 431;
    QTest::newRow("chunked") << post + "Transfer-Encoding: chunked\r\n\r\n1c\r\nGET /test/echo HTTP/1.1\r\n\r\n\r\n0\r\n\r\n" << 501;
    QTest::newRow("negative length") << post + "Content-Length: -1\r\n\r\n" << 400;
    QTest::newRow("not number") << post + "Content-Length: 1x\r\n\r\na" << 400;
    QTest::newRow("duplicate length") << post + "Content-Length: 1\r\ncontent-length: 2\r\n\r\nab" << 400;
    QTest::newRow("no request line") << QByteArray("abc\r\n\r\n") << 400;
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


// The requests in progress must be answered before the server stops
void TestUringServer::shutdown()
{
    Client idle;
    QCOMPARE(idle.get("/test/echo?s=a").status, 200);
    Client partial;
    partial.send("GET / HTT");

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

    QElapsedTimer timer;
    timer.start();
    TUringServer::instance()->stop();
    QVERIFY2(timer.elapsed() < 4000, qPrintable(QString::number(timer.elapsed())));
    threads.clear();
    QCOMPARE(answered.load(), 8 + 2);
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

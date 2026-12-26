#include <TfTest/TfTest>
#include "ttcpsocket.h"
#include <QElapsedTimer>
#include <QHostInfo>
#include <arpa/inet.h>
#include <atomic>
#include <functional>
#include <memory>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>


// Server with blocking sockets
class Server {
public:
    // Listens on the loopback address of IPv4 or IPv6
    explicit Server(int family = AF_INET)
    {
        _fd = ::socket(family, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_in addr4 {};
        addr4.sin_family = AF_INET;
        addr4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        sockaddr_in6 addr6 {};
        addr6.sin6_family = AF_INET6;
        addr6.sin6_addr = in6addr_loopback;
        sockaddr *addr = (family == AF_INET6) ? (sockaddr *)&addr6 : (sockaddr *)&addr4;
        socklen_t len = (family == AF_INET6) ? sizeof(addr6) : sizeof(addr4);

        if (::bind(_fd, addr, len) < 0 || ::listen(_fd, 64) < 0 || ::getsockname(_fd, addr, &len) < 0) {
            if (family == AF_INET6) {
                return;  // IPv6 not available
            }
            qFatal("Failed to start the server");
        }
        _port = ntohs((family == AF_INET6) ? addr6.sin6_port : addr4.sin_port);
    }
    ~Server() { ::close(_fd); }

    uint16_t port() const { return _port; }
    int accept() { return ::accept4(_fd, nullptr, nullptr, SOCK_CLOEXEC); }

private:
    int _fd {-1};
    uint16_t _port {0};
};


static void sendAll(int fd, const QByteArray &data)
{
    for (int64_t sent = 0; sent < data.length();) {
        auto len = ::send(fd, data.data() + sent, data.length() - sent, MSG_NOSIGNAL);
        if (len <= 0) {
            break;
        }
        sent += len;
    }
}


static QByteArray receive(TTcpSocket &socket, int64_t length, int msecs = 5000)
{
    QByteArray ret;
    while (ret.length() < length && socket.waitForDataReceived(msecs)) {
        ret += socket.receiveAll();
    }
    return ret;
}


class TestTcpSocket : public QObject
{
    Q_OBJECT
private slots:
    void sendReceive_data();
    void sendReceive();
    void receivePartially();
    void connectionRefused();
    void connectByHostName();
    void connectToUnknownHost();
    void connectToIPv6();
    void connectToNextAddress();
    void receiveTimeout();
    void disconnectedWhileWaiting();
    void disconnectedAfterData();
    void otherSocketNotTouched();
    void waitConcurrently();
    void concurrentAccess();
};


void TestTcpSocket::sendReceive_data()
{
    QTest::addColumn<int>("size");

    QTest::newRow("1") << 1;
    QTest::newRow("1KB") << 1024;
    QTest::newRow("1MB") << 1024 * 1024;
    QTest::newRow("16MB") << 16 * 1024 * 1024;
}


void TestTcpSocket::sendReceive()
{
    QFETCH(int, size);

    QByteArray data(size, '\0');
    for (int i = 0; i < size; ++i) {
        data[i] = (char)(i * 7 + i / 256);
    }

    Server server;
    std::thread echo([&]() {
        int fd = server.accept();
        QByteArray buf(size, '\0');
        if (::recv(fd, buf.data(), size, MSG_WAITALL) == size) {
            sendAll(fd, buf);
        }
        ::close(fd);
    });

    TTcpSocket socket;
    socket.connectToHost("127.0.0.1", server.port());
    bool connected = socket.waitForConnected(1000);
    int64_t sent = socket.sendData(data);
    bool res = socket.waitForDataSent(5000);
    QByteArray received = receive(socket, size);
    socket.close();
    echo.join();

    QVERIFY(connected);
    QCOMPARE(sent, (int64_t)size);
    QVERIFY(res);
    QVERIFY(received == data);  // not to print a large value
}


void TestTcpSocket::receivePartially()
{
    Server server;
    TTcpSocket socket;
    socket.connectToHost("127.0.0.1", server.port());
    QVERIFY(socket.waitForConnected(1000));
    int fd = server.accept();
    sendAll(fd, "0123456789");
    QVERIFY(socket.waitForDataReceived(1000));
    QCOMPARE(socket.receivedSize(), 10);

    char buf[16];
    QCOMPARE(socket.receiveData(buf, 4), 4);
    QCOMPARE(QByteArray(buf, 4), QByteArray("0123"));
    QVERIFY(socket.waitForDataReceived(0));  // the rest
    QCOMPARE(socket.receiveData(buf, sizeof(buf)), 6);
    QCOMPARE(QByteArray(buf, 6), QByteArray("456789"));
    QCOMPARE(socket.receivedSize(), 0);
    ::close(fd);
}


void TestTcpSocket::connectionRefused()
{
    uint16_t port;
    {
        Server server;
        port = server.port();
    }
    TTcpSocket socket;
    socket.connectToHost("127.0.0.1", port);
    bool res = (socket.state() != Tf::SocketState::Unconnected) && socket.waitForConnected(1000);
    QCOMPARE(res, false);
    QVERIFY(socket.state() != Tf::SocketState::Connected);
}


void TestTcpSocket::connectByHostName()
{
    Server server;
    TTcpSocket socket;
    socket.connectToHost("localhost", server.port());
    QVERIFY(socket.waitForConnected(1000));
    int fd = server.accept();
    sendAll(fd, "hello");
    QCOMPARE(receive(socket, 5), QByteArray("hello"));
    ::close(fd);
}


void TestTcpSocket::connectToUnknownHost()
{
    // Must not connect to this machine
    Server server;
    TTcpSocket socket;
    socket.connectToHost("unknown-host.invalid", server.port());
    QVERIFY(!socket.waitForConnected(1000));
    QCOMPARE(socket.state(), Tf::SocketState::Unconnected);
}


void TestTcpSocket::connectToIPv6()
{
    Server server(AF_INET6);
    if (!server.port()) {
        QSKIP("IPv6 not available");
    }

    TTcpSocket socket;
    socket.connectToHost("::1", server.port());
    QVERIFY(socket.waitForConnected(1000));
    int fd = server.accept();
    sendAll(fd, "hello");
    QCOMPARE(receive(socket, 5), QByteArray("hello"));
    ::close(fd);
}


void TestTcpSocket::connectToNextAddress()
{
    // The server listens on only one of the addresses of the host
    Server server(AF_INET6);
    if (!server.port() || !QHostInfo::fromName("localhost").addresses().contains(QHostAddress(QHostAddress::LocalHostIPv6))) {
        QSKIP("localhost has no IPv6 address");
    }

    TTcpSocket socket;
    QVERIFY(socket.setSocketOption(IPPROTO_TCP, TCP_NODELAY, 1));
    socket.connectToHost("localhost", server.port());
    QVERIFY(socket.waitForConnected(2000));
    int fd = server.accept();
    sendAll(fd, "hello");
    QCOMPARE(receive(socket, 5), QByteArray("hello"));

    // The option is kept
    int val = 0;
    socklen_t len = sizeof(val);
    QCOMPARE(::getsockopt(socket.socketDescriptor(), IPPROTO_TCP, TCP_NODELAY, &val, &len), 0);
    QVERIFY(val);
    ::close(fd);
}


void TestTcpSocket::receiveTimeout()
{
    Server server;
    TTcpSocket socket;
    socket.connectToHost("127.0.0.1", server.port());
    QVERIFY(socket.waitForConnected(1000));
    int fd = server.accept();

    QElapsedTimer timer;
    timer.start();
    QVERIFY(!socket.waitForDataReceived(300));
    QVERIFY(timer.elapsed() >= 290);
    QVERIFY(timer.elapsed() < 2000);

    // The connection is still available
    QCOMPARE(socket.state(), Tf::SocketState::Connected);
    sendAll(fd, "abc");
    QCOMPARE(receive(socket, 3), QByteArray("abc"));
    ::close(fd);
}


void TestTcpSocket::disconnectedWhileWaiting()
{
    Server server;
    TTcpSocket socket;
    socket.connectToHost("127.0.0.1", server.port());
    QVERIFY(socket.waitForConnected(1000));
    int fd = server.accept();
    std::thread closing([fd]() {
        Tf::msleep(200);
        ::close(fd);
    });

    // Must not wait for the timeout
    QElapsedTimer timer;
    timer.start();
    bool res = socket.waitForDataReceived(3000);
    auto elapsed = timer.elapsed();
    closing.join();
    QVERIFY(!res);
    QCOMPARE(socket.state(), Tf::SocketState::Unconnected);
    QVERIFY2(elapsed < 2000, qPrintable(QString("elapsed: %1 ms").arg(elapsed)));
}


void TestTcpSocket::disconnectedAfterData()
{
    // The data can be received even if the peer has closed the connection
    Server server;
    TTcpSocket socket;
    socket.connectToHost("127.0.0.1", server.port());
    QVERIFY(socket.waitForConnected(1000));
    int fd = server.accept();
    sendAll(fd, "last words");
    ::close(fd);
    Tf::msleep(50);

    QVERIFY(socket.waitForDataReceived(1000));
    char buf[4];
    QCOMPARE(socket.receiveData(buf, 4), 4);
    QCOMPARE(QByteArray(buf, 4), QByteArray("last"));
    QCOMPARE(socket.receiveAll(), QByteArray(" words"));
    QVERIFY(!socket.waitForDataReceived(1000));
}


void TestTcpSocket::otherSocketNotTouched()
{
    // A thread waiting for a socket must not access the receive buffers of
    // other sockets, because they are used in other threads
    Server server;
    TTcpSocket mine, other;
    mine.connectToHost("127.0.0.1", server.port());
    QVERIFY(mine.waitForConnected(1000));
    int fd1 = server.accept();
    other.connectToHost("127.0.0.1", server.port());
    QVERIFY(other.waitForConnected(1000));
    int fd2 = server.accept();

    sendAll(fd2, "for other");
    Tf::msleep(50);
    sendAll(fd1, "for mine");
    QCOMPARE(receive(mine, 8), QByteArray("for mine"));
    QVERIFY(!mine.waitForDataReceived(100));
    QCOMPARE(other.receivedSize(), 0);

    QCOMPARE(receive(other, 9), QByteArray("for other"));
    ::close(fd1);
    ::close(fd2);
}


void TestTcpSocket::waitConcurrently()
{
    // A thread waiting for a slow server doesn't block other threads
    Server server;
    TTcpSocket slow;
    slow.connectToHost("127.0.0.1", server.port());
    QVERIFY(slow.waitForConnected(1000));
    int fd1 = server.accept();
    TTcpSocket fast;
    fast.connectToHost("127.0.0.1", server.port());
    QVERIFY(fast.waitForConnected(1000));
    int fd2 = server.accept();

    std::thread waiting([&slow]() { slow.waitForDataReceived(1000); });
    Tf::msleep(100);
    sendAll(fd2, "abc");
    QElapsedTimer timer;
    timer.start();
    QByteArray res = receive(fast, 3);
    auto elapsed = timer.elapsed();
    waiting.join();
    ::close(fd1);
    ::close(fd2);
    QCOMPARE(res, QByteArray("abc"));
    QVERIFY2(elapsed < 500, qPrintable(QString("elapsed: %1 ms").arg(elapsed)));
}


void TestTcpSocket::concurrentAccess()
{
    // Echoes messages in many threads. Run it also with AddressSanitizer.
    constexpr int THREADS = 8;
    constexpr int COUNT = 300;
    Server server;
    std::atomic<int> errors {0};
    std::vector<std::thread> threads;

    for (int i = 0; i < THREADS; ++i) {
        threads.emplace_back([&server]() {
            int fd = server.accept();
            char buf[4096];
            ssize_t len;
            while ((len = ::recv(fd, buf, sizeof(buf), 0)) > 0) {
                sendAll(fd, QByteArray(buf, len));
            }
            ::close(fd);
        });
        threads.emplace_back([&server, &errors, i]() {
            TTcpSocket socket;
            socket.connectToHost("127.0.0.1", server.port());
            if (!socket.waitForConnected(5000)) {
                errors++;
                return;
            }
            for (int j = 0; j < COUNT; ++j) {
                const QByteArray data = QByteArray::number(i * COUNT + j).repeated(j + 1);
                socket.sendData(data);
                if (!socket.waitForDataSent(5000) || receive(socket, data.length()) != data) {
                    errors++;
                }
            }
        });
    }
    for (auto &th : threads) {
        th.join();
    }
    QCOMPARE(errors.load(), 0);
}


TF_TEST_MAIN(TestTcpSocket)
#include "tcpsocket.moc"

#pragma once
//
// HTTP client by a raw socket for the tests of the servers
//
#include <QByteArray>
#include <QElapsedTimer>
#include <TfCore>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

static int serverPort = 0;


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
    int descriptor() const { return _sd; }
    void close()
    {
        if (_sd >= 0) {
            ::close(_sd);
        }
        _sd = -1;
    }

    // Returns false if the server closed the connection before all the data was sent
    bool send(const QByteArray &data)
    {
        for (qsizetype len = 0; len < data.size();) {
            auto n = ::send(_sd, data.data() + len, data.size() - len, MSG_NOSIGNAL);
            if (n <= 0) {
                return false;
            }
            len += n;
        }
        return true;
    }

    // Specify false to hasBody for the response to HEAD, which has only a header
    Response receive(int delay = 0, bool hasBody = true)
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
        if (pos >= 0 && hasBody) {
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

protected:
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

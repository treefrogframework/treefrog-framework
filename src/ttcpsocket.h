#pragma once
#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QString>
#include <TGlobal>
#ifdef Q_OS_UNIX
#include <netinet/tcp.h>
#endif


class T_CORE_EXPORT TTcpSocket {
public:
    TTcpSocket();
    virtual ~TTcpSocket();

    Tf::SocketState state() const { return _state; }
    int socketDescriptor() const { return _socket; }
    void close();
    bool setSocketOption(int level, int optname, int val);
    void connectToHost(const QString &hostName, uint16_t port);
    bool waitForConnected(int msecs);
    bool waitForDataReceived(int msecs);
    bool waitForDataSent(int msecs);
    int64_t receivedSize() const { return _recvBuffer.size() - _recvPos; }
    int64_t receiveData(char *data, int64_t maxSize);
    QByteArray receiveAll();
    int64_t sendData(const char *data, int64_t size);
    int64_t sendData(const QByteArray &data) { return sendData(data.constData(), data.size()); }

private:
    struct SocketOption {
        int level {0};
        int name {0};
        int value {0};
    };

    bool isConnected() const { return _state == Tf::SocketState::Connected; }
    bool isDataReceived() const { return receivedSize() > 0; }
    bool isDataSent() const { return _sendPos == _sendBuffer.size(); }
    bool waitUntil(bool (TTcpSocket::*method)() const, int msecs);
    void connectToNextAddress();
    bool finishConnecting();
    bool receive();
    bool flush();
    int64_t trySend(const char *data, int64_t size);

    int _socket {-1};  // -1 if closed
    Tf::SocketState _state {Tf::SocketState::Unconnected};
    QByteArray _recvBuffer;
    int64_t _recvPos {0};  // Start of the data not read yet
    QByteArray _sendBuffer;
    int64_t _sendPos {0};  // Start of the data not sent yet
    QList<SocketOption> _options;
    QList<QHostAddress> _addresses;  // Not tried to connect yet
    uint16_t _port {0};

    T_DISABLE_COPY(TTcpSocket)
    T_DISABLE_MOVE(TTcpSocket)
};

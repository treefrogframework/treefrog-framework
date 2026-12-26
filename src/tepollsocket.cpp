/* Copyright (c) 2013-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tepollsocket.h"
#include "tepoll.h"
#include "tfcore.h"
#include "tsendbuffer.h"
#include <THttpHeader>
#include <TSystemGlobal>
#include <TWebApplication>
#include <TMultiplexingServer>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSet>
#include <algorithm>
#include <mutex>
#include <poll.h>

class SendData;

union tf_sockaddr {
    sockaddr a;
    sockaddr_in a4;
    sockaddr_in6 a6;
};


namespace {
int sendBufSize = 0;
int recvBufSize = 0;
QSet<TEpollSocket *> socketManager;


void setAddressAndPort(const QHostAddress &address, uint16_t port, tf_sockaddr *aa, int &addrSize)
{
    if (address.protocol() == QAbstractSocket::IPv6Protocol || address.protocol() == QAbstractSocket::AnyIPProtocol) {
        std::memset(&aa->a6, 0, sizeof(sockaddr_in6));
        aa->a6.sin6_family = AF_INET6;
        //aa->a6.sin6_scope_id = QNetworkInterface::interfaceIndexFromName(address.scopeId());
        aa->a6.sin6_port = htons(port);
        auto tmp = address.toIPv6Address();
        std::memcpy(&aa->a6.sin6_addr, &tmp, sizeof(tmp));
        addrSize = sizeof(sockaddr_in6);
    } else {
        std::memset(&aa->a4, 0, sizeof(sockaddr_in));
        aa->a4.sin_family = AF_INET;
        aa->a4.sin_port = htons(port);
        aa->a4.sin_addr.s_addr = htonl(address.toIPv4Address());
        addrSize = sizeof(sockaddr_in);
    }
}

}

TSendBuffer *TEpollSocket::createSendBuffer(const QByteArray &header, const QFileInfo &file, bool autoRemove, TAccessLogger &&logger)
{
    return new TSendBuffer(header, file, autoRemove, std::move(logger));
}


TSendBuffer *TEpollSocket::createSendBuffer(const QByteArray &data)
{
    return new TSendBuffer(data);
}


void TEpollSocket::initBuffer(int socketDescriptor)
{
    constexpr int BUF_SIZE = 128 * 1024;
    static std::once_flag once;

    // Sockets are created in any thread
    std::call_once(once, [socketDescriptor]() {
        int res;
        socklen_t optlen;

        optlen = sizeof(int);
        res = getsockopt(socketDescriptor, SOL_SOCKET, SO_SNDBUF, &sendBufSize, &optlen);
        if (res < 0) {
            sendBufSize = BUF_SIZE;
        }
        optlen = sizeof(int);
        res = getsockopt(socketDescriptor, SOL_SOCKET, SO_RCVBUF, &recvBufSize, &optlen);
        if (res < 0) {
            recvBufSize = BUF_SIZE;
        }
    });
}


/*!
  Constructor. If \a registering is false, the socket isn't registered in TEpoll
  and is used only by the thread owning it; use pollUntil() to wait for events.
*/
TEpollSocket::TEpollSocket(bool registering, int family) :
    _registered(registering)
{
    _socket = ::socket(family, (SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK), 0);
    tSystemDebug("TEpollSocket  socket:{}", _socket);
    if (_registered) {
        socketManager.insert(this);
    }
    initBuffer(_socket);
}


TEpollSocket::TEpollSocket(int socketDescriptor, Tf::SocketState state, const QHostAddress &peerAddress) :
    _socket(socketDescriptor),
    _state(state),
    _peerAddress(peerAddress)
{
    tSystemDebug("TEpollSocket  socket:{}", _socket);
    socketManager.insert(this);
    initBuffer(_socket);
}


TEpollSocket::~TEpollSocket()
{
    tSystemDebug("TEpollSocket::destructor");

    close();
    unregister();

    while (!_sendBuffer.isEmpty()) {
        TSendBuffer *buf = _sendBuffer.dequeue();
        delete buf;
    }
}


void TEpollSocket::release()
{
    delete this;
}

// Removes from the containers, which are accessed only in the thread of the server
void TEpollSocket::unregister()
{
    if (_registered) {
        _registered = false;
        socketManager.remove(this);
        TMultiplexingServer::instance()->_garbageSockets.remove(this);
    }
}

// Disposes for gabage collection
void TEpollSocket::dispose()
{
    close();
    if (autoDelete()) {
        TMultiplexingServer::instance()->_garbageSockets.insert(this);
    }
}


void TEpollSocket::close()
{
    QMutexLocker locker(&_sendMutex);  // The descriptor may be in use in TEpoll::setSendData()
    if (_socket > 0) {
        tf_close_socket(_socket);
        _socket = 0;
    }
    _state = Tf::SocketState::Unconnected;
}


void TEpollSocket::connectToHost(const QHostAddress &address, uint16_t port)
{
    tf_sockaddr aa;
    int addrSize;
    setAddressAndPort(address, port, &aa, addrSize);

    int res = tf_connect(_socket, (struct sockaddr *)&aa.a, addrSize);
    if (res < 0 && errno != EINPROGRESS) {
        tSystemError("Failed connect");
        close();
        return;
    }

    tSystemDebug("TCP connection state: {}", res);
    _state = (res == 0) ? Tf::SocketState::Connected : Tf::SocketState::Connecting;
    _peerAddress = address;
    if (_registered) {
        watch();
    }
}


bool TEpollSocket::watch()
{
    bool ret = false;

    switch (state()) {
    case Tf::SocketState::Unconnected:
        break;

    case Tf::SocketState::Connecting:  // fall through
    case Tf::SocketState::Connected:
        ret = TEpoll::instance()->addPoll(this, (EPOLLIN | EPOLLOUT | EPOLLET));
        if (!ret) {
            close();
        }
        break;

    default:
        tSystemError("Logic error [{}:{}]", __FILE__, __LINE__);
        break;
    }
    return ret;
}


/*!
  Receives data
  @return  0:success  -1:error
 */
int TEpollSocket::recv()
{
    int ret = 0;
    int err = 0;
    int len;

    for (;;) {
        void *buf = getRecvBuffer(recvBufSize);
        errno = 0;
        len = tf_recv(_socket, buf, recvBufSize, 0);
        err = errno;

        if (len <= 0) {
            break;
        }

        // Read successfully
        seekRecvBuffer(len);
    }

    if (!len && !err) {
        tSystemDebug("Socket disconnected : sd:{}", _socket);
        ret = -1;
    } else {
        if (len < 0 || err > 0) {
            switch (err) {
            case EAGAIN:
                break;

            case ECONNRESET:
                tSystemDebug("Socket disconnected : sd:{}  errno:{}", _socket, err);
                ret = -1;
                break;

            default:
                tSystemError("Failed recv : sd:{}  errno:{}  len:{}", _socket, err, len);
                ret = -1;
                break;
            }
        }
    }
    return ret;
}

/*!
  Sends data
  @return  0:success  -1:error
 */
int TEpollSocket::send()
{
    int ret = 0;
    QMutexLocker locker(&_sendMutex);

    if (_sendBuffer.isEmpty()) {
        return ret;
    }

    while (!_sendBuffer.isEmpty()) {
        TSendBuffer *buf = _sendBuffer.head();
        TAccessLogger &logger = buf->accessLogger();

        int len = 0;
        int err = 0;
        for (;;) {
            len = sendBufSize;
            void *data = buf->getData(len);
            if (len == 0) {
                break;
            }

            errno = 0;
            len = tf_send(_socket, data, len);
            err = errno;

            if (len <= 0) {
                break;
            }

            // Sent successfully
            buf->seekData(len);
            logger.setResponseBytes(logger.responseBytes() + len);
        }

        if (buf->atEnd()) {
            logger.write();  // Writes access log
            delete _sendBuffer.dequeue();  // delete send-buffer obj
        }

        if (len < 0) {
            switch (err) {
            case EAGAIN:
                break;

            case EPIPE:  // FALLTHRU
            case ECONNRESET:
                tSystemDebug("Socket disconnected : sd:{}  errno:{}", _socket, err);
                logger.setResponseBytes(-1);
                ret = -1;
                break;

            default:
                tSystemError("Failed send : sd:{}  errno:{}  len:{}", _socket, err, len);
                logger.setResponseBytes(-1);
                ret = -1;
                break;
            }

            break;
        }
    }
    return ret;
}


void *TEpollSocket::getRecvBuffer(int size)
{
    int len = _recvBuffer.size();
    _recvBuffer.reserve(len + size);
    return _recvBuffer.data() + len;
}


bool TEpollSocket::seekRecvBuffer(int pos)
{
    int size = _recvBuffer.size();
    if (Q_UNLIKELY(pos <= 0 || size + pos > _recvBuffer.capacity())) {
        Q_ASSERT(0);
        return false;
    }

    size += pos;
    _recvBuffer.resize(size);
    return true;
}


bool TEpollSocket::setSocketOption(int level, int optname, int val)
{
    if (_socket < 1) {
        tSystemError("Logic error [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    int res = ::setsockopt(_socket, level, optname, &val, sizeof(val));
    if (res < 0) {
        tSystemError("setsockopt error: {}  [{}:{}]", res, __FILE__, __LINE__);
    }
    return !res;
}


void TEpollSocket::enqueueSendData(TSendBuffer *buffer)
{
    QMutexLocker locker(&_sendMutex);
    _sendBuffer.enqueue(buffer);
}


void TEpollSocket::setSocketDescriptor(int socketDescriptor)
{
    _socket = socketDescriptor;
}


void TEpollSocket::sendData(const QByteArray &header, QIODevice *body, bool autoRemove, TAccessLogger &&accessLogger)
{
    TEpoll::instance()->setSendData(this, header, body, autoRemove, std::move(accessLogger));
}


void TEpollSocket::sendData(const QByteArray &data)
{
    TEpoll::instance()->setSendData(this, data);
}


int64_t TEpollSocket::receiveData(char *buffer, int64_t length)
{
    int64_t len = std::min(length, (int64_t)_recvBuffer.length());
    if (len > 0) {
        std::memcpy(buffer, _recvBuffer.data(), len);
        _recvBuffer.remove(0, len);
    }
    return len;
}


QByteArray TEpollSocket::receiveAll()
{
    QByteArray res = _recvBuffer;
    _recvBuffer.clear();
    return res;
}


bool TEpollSocket::waitUntil(bool (TEpollSocket::*method)(), int msecs)
{
    QElapsedTimer elapsed;
    elapsed.start();

    while (!(this->*method)()) {
        int ms = msecs - elapsed.elapsed();
        if (ms <= 0) {
            break;
        }

        if (TMultiplexingServer::instance()->processEvents(ms) < 0) {
            break;
        }

        if (state() == Tf::SocketState::Unconnected) {
            break;  // Disconnected
        }
    }
    return (this->*method)();
}

/*!
  Waits for up to \a msecs milliseconds until the \a method returns true,
  processing the events of this socket only. Returns immediately if the
  connection is closed. For the sockets not registered in TEpoll.
*/
bool TEpollSocket::pollUntil(bool (TEpollSocket::*method)(), int msecs)
{
    QElapsedTimer elapsed;
    elapsed.start();

    while (!(this->*method)() && state() != Tf::SocketState::Unconnected) {
        const bool connecting = (state() == Tf::SocketState::Connecting);
        struct pollfd pfd = {_socket, POLLIN, 0};
        if (connecting) {
            pfd.events = POLLOUT;
        } else if (!isDataSent()) {
            pfd.events |= POLLOUT;
        }

        int ms = std::max(msecs - (int)elapsed.elapsed(), 0);
        int res = ::poll(&pfd, 1, ms);
        if (res < 0) {
            if (errno == EINTR) {
                continue;
            }
            tSystemError("Failed poll : sd:{}  errno:{}", _socket, errno);
            break;
        }

        if (!res) {
            break;  // timeout
        }

        if (connecting) {
            int err = 0;
            socklen_t len = sizeof(err);
            if (getsockopt(_socket, SOL_SOCKET, SO_ERROR, &err, &len) < 0 || err) {
                tSystemError("Failed connect : sd:{}  errno:{}", _socket, err);
                close();
            } else {
                _state = Tf::SocketState::Connected;
            }
            continue;
        }

        if ((pfd.revents & POLLOUT) && send() < 0) {
            close();
            break;
        }

        if ((pfd.revents & (POLLIN | POLLHUP | POLLERR)) && recv() < 0) {
            close();  // The received data is still available
        }
    }
    return (this->*method)();
}


bool TEpollSocket::waitForConnected(int msecs)
{
    return waitUntil((bool (TEpollSocket::*)())&TEpollSocket::isConnected, msecs);
}


bool TEpollSocket::waitForDataSent(int msecs)
{
    return waitUntil((bool (TEpollSocket::*)())&TEpollSocket::isDataSent, msecs);
}


bool TEpollSocket::waitForDataReceived(int msecs)
{
    return waitUntil((bool (TEpollSocket::*)())&TEpollSocket::isDataReceived, msecs);
}


void TEpollSocket::disconnect()
{
    TEpoll::instance()->setDisconnect(this);
}


void TEpollSocket::switchToWebSocket(const THttpRequestHeader &header)
{
    TEpoll::instance()->setSwitchToWebSocket(this, header);
}


int TEpollSocket::bufferedListCount() const
{
    QMutexLocker locker(&_sendMutex);
    return _sendBuffer.count();
}


QSet<TEpollSocket *> TEpollSocket::allSockets()
{
    return socketManager;
}

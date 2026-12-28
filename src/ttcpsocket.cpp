/* Copyright (c) 2015-2026, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tfcore.h"
#include "ttcpsocket.h"
#include "tapplicationserverbase.h"
#include "tsystemglobal.h"
#include <QHostInfo>
#include <QNetworkInterface>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <utility>

constexpr int RECV_BUF_SIZE = 64 * 1024;
constexpr int64_t MAX_SEND_SIZE = 1024 * 1024 * 1024;  // per call, the length is int on Windows

namespace {

// Resolves the host name or the address, IPv4 addresses first
QList<QHostAddress> resolve(const QString &hostName)
{
    QHostAddress address;
    if (address.setAddress(hostName)) {
        return {address};
    }

    const QHostInfo info = QHostInfo::fromName(hostName);
    QList<QHostAddress> addresses = info.addresses();
    if (addresses.isEmpty()) {
        tSystemError("Host not found: {}  {}", hostName, info.errorString());
    }
    std::stable_partition(addresses.begin(), addresses.end(), [](const QHostAddress &addr) {
        return addr.protocol() == QAbstractSocket::IPv4Protocol;
    });
    return addresses;
}

// Converts the address into the sockaddr structure and returns the length of it
socklen_t toSockaddr(const QHostAddress &address, uint16_t port, sockaddr_storage &storage)
{
    std::memset(&storage, 0, sizeof(storage));

    if (address.protocol() == QAbstractSocket::IPv6Protocol) {
        auto *addr = (sockaddr_in6 *)&storage;
        const Q_IPV6ADDR ip = address.toIPv6Address();
        addr->sin6_family = AF_INET6;
        addr->sin6_port = htons(port);
        addr->sin6_scope_id = QNetworkInterface::interfaceIndexFromName(address.scopeId());
        std::memcpy(&addr->sin6_addr, &ip, sizeof(ip));
        return sizeof(sockaddr_in6);
    }

    auto *addr = (sockaddr_in *)&storage;
    addr->sin_family = AF_INET;
    addr->sin_port = htons(port);
    addr->sin_addr.s_addr = htonl(address.toIPv4Address());
    return sizeof(sockaddr_in);
}

}  // namespace

/*!
  \class TTcpSocket
  \brief The TTcpSocket class is a TCP client socket for the drivers of the
  databases.

  Unlike QTcpSocket, it depends on neither the event loop nor the thread affinity
  of Qt; only the value classes of Qt are used here. The events of the socket are
  processed only in the functions waitForXXX(), which block the calling thread.
  So an object can be used in any thread and be handed over to another thread,
  but not be used in several threads at the same time.
*/

/*!
  Constructor.
*/
TTcpSocket::TTcpSocket()
{
    // Required on Windows
    static std::once_flag once;
    std::call_once(once, TApplicationServerBase::nativeSocketInit);
}


/*!
  Destructor. Closes the connection.
*/
TTcpSocket::~TTcpSocket()
{
    close();
}


/*!
  Closes the connection. The data already received is still available, and the
  data not sent yet is discarded.
*/
void TTcpSocket::close()
{
    if (_socket >= 0) {
        tf_close_socket(_socket);
        _socket = -1;
    }
    _state = Tf::SocketState::Unconnected;
    _sendBuffer.resize(0);
    _sendPos = 0;
}


/*!
  Sets the socket option \a optname of the \a level to \a val. The options are
  kept and also set to the sockets which will be created by connectToHost().
*/
bool TTcpSocket::setSocketOption(int level, int optname, int val)
{
    _options.push_back({level, optname, val});
    if (_socket < 0) {
        return true;
    }
    return !::setsockopt(_socket, level, optname, (const char *)&val, sizeof(val));
}


/*!
  Starts connecting to the \a hostName, a name or an IP address, on the \a port.
  Resolving the name blocks. Call waitForConnected() to establish the connection.
*/
void TTcpSocket::connectToHost(const QString &hostName, uint16_t port)
{
    if (_state != Tf::SocketState::Unconnected) {
        tSystemWarn("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return;
    }

    _recvBuffer.resize(0);
    _recvPos = 0;
    _port = port;
    _addresses = resolve(hostName);
    connectToNextAddress();
}

// Starts connecting to the next address, skipping the ones failed immediately
void TTcpSocket::connectToNextAddress()
{
    close();

    while (!_addresses.isEmpty() && _state == Tf::SocketState::Unconnected) {
        sockaddr_storage addr;
        const socklen_t len = toSockaddr(_addresses.takeFirst(), _port, addr);

        _socket = tf_tcp_socket(addr.ss_family);
        if (_socket < 0) {
            tSystemError("Failed to create a socket  errno:{}", tf_socket_error());
            continue;
        }

        for (auto &opt : _options) {
            if (::setsockopt(_socket, opt.level, opt.name, (const char *)&opt.value, sizeof(opt.value)) < 0) {
                tSystemError("setsockopt error : sd:{}  errno:{}", _socket, tf_socket_error());
            }
        }

        if (!::connect(_socket, (const sockaddr *)&addr, len)) {
            _state = Tf::SocketState::Connected;
        } else if (int err = tf_socket_error(); tf_would_block(err)) {
            _state = Tf::SocketState::Connecting;
        } else {
            tSystemError("Failed connect : sd:{}  errno:{}", _socket, err);
            close();
        }
    }
}


/*!
  Waits for up to \a msecs milliseconds until the connection is established. If
  the host has several addresses, tries them in order within the time. Returns
  true if connected.
*/
bool TTcpSocket::waitForConnected(int msecs)
{
    if (_state == Tf::SocketState::Unconnected) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    const auto start = std::chrono::steady_clock::now();

    while (_state != Tf::SocketState::Connected) {
        // Shares the rest of the time among the addresses
        const int elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        const int ms = std::max(msecs - elapsed, 0) / (int)(_addresses.size() + 1);
        if (_state == Tf::SocketState::Connecting && waitUntil(&TTcpSocket::isConnected, ms)) {
            break;
        }

        if (_addresses.isEmpty()) {
            return false;
        }
        connectToNextAddress();
    }
    return true;
}


/*!
  Waits for up to \a msecs milliseconds until data is received. Returns true if
  there is data to read. Returns false immediately if the peer closes the
  connection.
*/
bool TTcpSocket::waitForDataReceived(int msecs)
{
    if (isDataReceived()) {
        return true;  // May have been disconnected after receiving
    }

    if (_state != Tf::SocketState::Connected) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return false;
    }
    return waitUntil(&TTcpSocket::isDataReceived, msecs);
}


/*!
  Waits for up to \a msecs milliseconds until all data passed to sendData() is
  sent. The data received while waiting is kept in the buffer.
*/
bool TTcpSocket::waitForDataSent(int msecs)
{
    if (_state != Tf::SocketState::Connected) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return false;
    }
    return waitUntil(&TTcpSocket::isDataSent, msecs) && _state == Tf::SocketState::Connected;
}


/*!
  Reads up to \a maxSize bytes of the received data into \a data and returns the
  number of bytes read. Returns -1 if disconnected and there is no data.
*/
int64_t TTcpSocket::receiveData(char *data, int64_t maxSize)
{
    if (_state != Tf::SocketState::Connected && !isDataReceived()) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return -1;
    }

    const int64_t len = std::min(maxSize, receivedSize());
    if (len <= 0) {
        return 0;
    }

    std::memcpy(data, _recvBuffer.constData() + _recvPos, len);
    _recvPos += len;
    if (_recvPos == _recvBuffer.size()) {
        _recvBuffer.resize(0);  // keeps the capacity
        _recvPos = 0;
    }
    return len;
}


/*!
  Returns all the received data and removes it from the buffer.
*/
QByteArray TTcpSocket::receiveAll()
{
    QByteArray data = std::exchange(_recvBuffer, QByteArray());
    return data.remove(0, std::exchange(_recvPos, 0));
}


/*!
  Sends \a size bytes of the \a data without blocking and returns \a size, or -1
  if failed. The rest which couldn't be sent is copied into the buffer and is
  sent in waitForDataSent().
*/
int64_t TTcpSocket::sendData(const char *data, int64_t size)
{
    if (_state != Tf::SocketState::Connected) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return -1;
    }

    int64_t sent = 0;
    if (isDataSent()) {
        sent = trySend(data, size);
        if (sent < 0) {
            close();
            return -1;
        }
    }

    if (sent < size) {
        _sendBuffer.append(data + sent, size - sent);
    }
    return size;
}

// Sends the data until the socket would block. Returns the sent size, or -1 if failed
int64_t TTcpSocket::trySend(const char *data, int64_t size)
{
    int64_t sent = 0;

    while (sent < size) {
        int len = tf_send(_socket, data + sent, std::min(size - sent, MAX_SEND_SIZE));
        if (len > 0) {
            sent += len;
            continue;
        }

        int err = tf_socket_error();
        if (len < 0 && tf_would_block(err)) {
            break;
        }
        tSystemError("Failed send : sd:{}  errno:{}", _socket, err);
        return -1;
    }
    return sent;
}

// Sends the data in the buffer. Returns false if failed
bool TTcpSocket::flush()
{
    int64_t sent = trySend(_sendBuffer.constData() + _sendPos, _sendBuffer.size() - _sendPos);
    if (sent < 0) {
        return false;
    }

    _sendPos += sent;
    if (isDataSent()) {
        _sendBuffer.resize(0);
        _sendPos = 0;
    }
    return true;
}

// Receives data until the socket would block. Returns false if disconnected
bool TTcpSocket::receive()
{
    char buf[RECV_BUF_SIZE];

    for (;;) {
        int len = tf_recv(_socket, buf, sizeof(buf));
        if (len > 0) {
            _recvBuffer.append(buf, len);
            continue;
        }

        if (!len) {
            tSystemDebug("Socket disconnected : sd:{}", _socket);
            return false;
        }

        int err = tf_socket_error();
        if (tf_would_block(err)) {
            return true;
        }
        tSystemError("Failed recv : sd:{}  errno:{}", _socket, err);
        return false;
    }
}

// Checks the result of the connecting. Returns false if failed
bool TTcpSocket::finishConnecting()
{
    int err = 0;
    socklen_t len = sizeof(err);
    if (::getsockopt(_socket, SOL_SOCKET, SO_ERROR, (char *)&err, &len) < 0) {
        err = tf_socket_error();
    }

    if (err) {
        tSystemError("Failed connect : sd:{}  errno:{}", _socket, err);
        return false;
    }
    _state = Tf::SocketState::Connected;
    return true;
}

// Processes the events of the socket for up to msecs milliseconds until the
// method returns true or the connection is closed
bool TTcpSocket::waitUntil(bool (TTcpSocket::*method)() const, int msecs)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(msecs);

    while (!(this->*method)() && _state != Tf::SocketState::Unconnected) {
        const bool connecting = (_state == Tf::SocketState::Connecting);
        pollfd pfd {};
        pfd.fd = _socket;
        if (!connecting) {
            pfd.events |= POLLIN;
        }
        if (connecting || !isDataSent()) {
            pfd.events |= POLLOUT;
        }

        const auto rest = std::chrono::ceil<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        int res = tf_poll(&pfd, 1, std::max((int)rest.count(), 0));
        if (res < 0) {
            tSystemError("Failed poll : sd:{}  errno:{}", _socket, tf_socket_error());
            close();
            break;
        }

        if (!res) {
            break;  // timeout
        }

        bool ok = true;
        if (connecting) {
            ok = finishConnecting();
        } else {
            if (pfd.revents & ~POLLOUT) {
                ok = receive();  // Also detects disconnections and errors
            }
            if (ok && (pfd.revents & POLLOUT)) {
                ok = flush();
            }
        }

        if (!ok) {
            // The data already received is still available. The data not sent
            // must not be regarded as sent, see waitForDataSent()
            close();
        }
    }
    return (this->*method)();
}

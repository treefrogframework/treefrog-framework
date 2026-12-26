#include "ttcpsocket.h"
#include "tepollsocket.h"
#include "tsystemglobal.h"
#include <QElapsedTimer>
#include <QHostInfo>
#include <TWebApplication>
#include <algorithm>

namespace {

// Only the server of MPM epoll processes the events of all sockets in a
// thread. Otherwise, each thread waits for the events of its own socket.
inline bool usesEpoll()
{
    return Tf::app()->multiProcessingModule() == TWebApplication::MultiProcessingModule::Epoll;
}

}


TTcpSocket::TTcpSocket() :
    _esocket(new TEpollSocket(usesEpoll()))
{ }


TTcpSocket::~TTcpSocket()
{
    delete _esocket;
}


int TTcpSocket::socketDescriptor() const
{
    return _esocket->socketDescriptor();
}


bool TTcpSocket::setSocketOption(int level, int optname, int val)
{
    _options.append({level, optname, val});  // For the sockets created later
    return _esocket->setSocketOption(level, optname, val);
}


void TTcpSocket::connectToHost(const QString &hostName, uint16_t port)
{
    if (state() != Tf::SocketState::Unconnected) {
        tSystemWarn("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return;
    }

    QHostAddress address;
    if (address.setAddress(hostName)) {
        _addresses = {address};
    } else {
        // Resolves the name, IPv4 addresses first
        const QHostInfo info = QHostInfo::fromName(hostName);
        _addresses = info.addresses();
        std::stable_partition(_addresses.begin(), _addresses.end(), [](const QHostAddress &addr) {
            return addr.protocol() == QAbstractSocket::IPv4Protocol;
        });

        if (_addresses.isEmpty()) {
            tSystemError("Host not found: {}  {}", hostName, info.errorString());
            return;
        }
    }

    _port = port;
    connectToNextAddress();
}

// Starts connecting to the next address, skipping the ones failed immediately
void TTcpSocket::connectToNextAddress()
{
    do {
        const QHostAddress address = _addresses.takeFirst();
        const bool ipv6 = (address.protocol() == QAbstractSocket::IPv6Protocol);

        if (_connecting || ipv6) {
            // The socket is unusable for the address
            delete _esocket;
            _esocket = new TEpollSocket(usesEpoll(), (ipv6 ? AF_INET6 : AF_INET));
            for (auto &opt : _options) {
                _esocket->setSocketOption(opt.level, opt.name, opt.value);
            }
        }

        _connecting = true;
        _esocket->setAutoDelete(false);
        _esocket->connectToHost(address, _port);
    } while (state() == Tf::SocketState::Unconnected && !_addresses.isEmpty());
}


bool TTcpSocket::waitUntil(bool (TEpollSocket::*method)(), int msecs)
{
    return usesEpoll() ? _esocket->waitUntil(method, msecs) : _esocket->pollUntil(method, msecs);
}


bool TTcpSocket::waitForConnected(int msecs)
{
    if (state() == Tf::SocketState::Unconnected) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    QElapsedTimer elapsed;
    elapsed.start();

    while (state() != Tf::SocketState::Connected) {
        // Shares the rest of the time among the addresses
        const int ms = std::max(msecs - (int)elapsed.elapsed(), 0) / (_addresses.count() + 1);
        if (state() == Tf::SocketState::Connecting && waitUntil((bool (TEpollSocket::*)())&TEpollSocket::isConnected, ms)) {
            break;
        }

        if (_addresses.isEmpty()) {
            return false;
        }
        connectToNextAddress();
    }
    return true;
}


bool TTcpSocket::waitForDataReceived(int msecs)
{
    if (receivedSize() > 0) {
        return true;  // May have been disconnected after receiving
    }

    if (state() != Tf::SocketState::Connected) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    return waitUntil((bool (TEpollSocket::*)())&TEpollSocket::isDataReceived, msecs);
}


bool TTcpSocket::waitForDataSent(int msecs)
{
    if (state() != Tf::SocketState::Connected) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    return waitUntil((bool (TEpollSocket::*)())&TEpollSocket::isDataSent, msecs);
}


Tf::SocketState TTcpSocket::state() const
{
    return _esocket->state();
}


int64_t TTcpSocket::receivedSize() const
{
    return _esocket->receivedSize();
}


int64_t TTcpSocket::receiveData(char *data, int64_t maxSize)
{
    if (state() != Tf::SocketState::Connected && receivedSize() <= 0) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return -1;
    }

    return _esocket->receiveData(data, maxSize);
}


QByteArray TTcpSocket::receiveAll()
{
    if (state() != Tf::SocketState::Connected && receivedSize() <= 0) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return QByteArray();
    }

    return _esocket->receiveAll();
}


int64_t TTcpSocket::sendData(const char *data, int64_t size)
{
    QByteArray buf(data, size);
    return sendData(buf);
}


int64_t TTcpSocket::sendData(const QByteArray &data)
{
    if (state() != Tf::SocketState::Connected) {
        tSystemError("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return -1;
    }

    if (usesEpoll()) {
        _esocket->sendData(data);
    } else {
        _esocket->enqueueSendData(TEpollSocket::createSendBuffer(data));
        if (_esocket->send() < 0) {  // The rest is sent in waitForDataSent()
            _esocket->close();
            return -1;
        }
    }
    return data.length();
}


void TTcpSocket::close()
{
    tSystemDebug("TTcpSocket::close");
    _esocket->close();
}

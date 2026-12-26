#include "ttcpsocket.h"
#include "tepollsocket.h"
#include "tsystemglobal.h"
#include <TWebApplication>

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
    return _esocket->setSocketOption(level, optname, val);
}


void TTcpSocket::connectToHost(const QString &hostName, uint16_t port)
{
    if (state() != Tf::SocketState::Unconnected) {
        tSystemWarn("Invalid socket state [{}:{}]", __FILE__, __LINE__);
        return;
    }

    _esocket->setAutoDelete(false);
    _esocket->connectToHost(QHostAddress(hostName), port);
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

    if (state() == Tf::SocketState::Connected) {
        return true;
    }

    return waitUntil((bool (TEpollSocket::*)())&TEpollSocket::isConnected, msecs);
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

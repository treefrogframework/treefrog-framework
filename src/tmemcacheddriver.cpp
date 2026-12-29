/* Copyright (c) 2022, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tfcore.h"
#include "tmemcacheddriver.h"
#include "tsystemglobal.h"
#include "ttcpsocket.h"
#include <QElapsedTimer>


TMemcachedDriver::TMemcachedDriver() :
    TKvsDriver()
{
}


TMemcachedDriver::~TMemcachedDriver()
{
    close();
    delete _client;
}


bool TMemcachedDriver::isOpen() const
{
    return (_client) ? _client->state() == Tf::SocketState::Connected : false;
}


bool TMemcachedDriver::open(const QString &, const QString &, const QString &, const QString &host, uint16_t port, const QString &)
{
    if (isOpen()) {
        return true;
    }

    _host = (host.isEmpty()) ? "localhost" : host;
    _port = (port == 0) ? DEFAULT_PORT : port;
    tSystemDebug("memcached open host:{}  port:{}", _host, _port);

    delete _client;  // Disconnected one
    _client = new TTcpSocket;
    _client->setSocketOption(IPPROTO_TCP, TCP_NODELAY, 1);
    _client->connectToHost(_host, _port);

    bool ret = _client->waitForConnected(1000);
    if (ret) {
        tSystemDebug("Memcached open successfully. sd:{}", _client->socketDescriptor());
    } else {
        tSystemError("Memcached open failed");
        close();
    }
    return ret;
}


void TMemcachedDriver::close()
{
    if (isOpen()) {
        _client->close();
    }
}


bool TMemcachedDriver::writeCommand(const QByteArray &command)
{
    if (!isOpen()) {
        tSystemError("Not open memcached session  [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    int64_t len = _client->sendData(command);
    if (len < 0) {
        tSystemError("Socket send error  [{}:{}]", __FILE__, __LINE__);
        return false;
    }
    return _client->waitForDataSent(5000);
}


QByteArray TMemcachedDriver::readReply(int msecs)
{
    QByteArray buffer;

    if (!isOpen()) {
        tSystemError("Not open memcached session  [{}:{}]", __FILE__, __LINE__);
        return buffer;
    }

    if (!_client->waitForDataReceived(msecs)) {
        tSystemWarn("memcached response timeout");
        return buffer;
    }

    int64_t recvlen = _client->receivedSize();
    if (recvlen <= 0) {
        tSystemError("Socket recv error  [{}:{}]", __FILE__, __LINE__);
        return buffer;
    }

    buffer.resize(recvlen);
    _client->receiveData(buffer.data(), recvlen);
    return buffer;
}


bool TMemcachedDriver::command(const QByteArray &cmd)
{
    QByteArray response;
    tSystemDebug("memcached command: {}", cmd.data());
    request(cmd, 0);
    return true;
}

/*!
  Sends the \a command over this connection, waiting for a reply up to \a msecs
  milliseconds and returns the reply. If \a msecs is 0, this function will return
  immediately.
*/
QByteArray TMemcachedDriver::request(const QByteArray &command, int msecs)
{
    if (!isOpen()) [[unlikely]] {
        tSystemError("Not open memcached session  [{}:{}]", __FILE__, __LINE__);
        return QByteArray();
    }

    if (!writeCommand(command)) {
        tSystemError("memcached write error  [{}:{}]", __FILE__, __LINE__);
        close();
        return QByteArray();
    }

    if (msecs <= 0) {
        return QByteArray();
    }

    QByteArray reply;
    QElapsedTimer elapsed;
    elapsed.start();

    for (;;) {
        int ms = msecs - (int)elapsed.elapsed();
        QByteArray data = (ms > 0) ? readReply(ms) : QByteArray();
        if (data.isEmpty()) {
            tSystemError("memcached read error  received:{}  [{}:{}]", (qint64)reply.length(), __FILE__, __LINE__);
            break;
        }
        reply += data;

        int64_t len = replyLength(reply);
        if (len == reply.length()) {
            return reply;
        }

        if (len > 0 && len < reply.length()) {
            tSystemError("Invalid memcached reply  [{}:{}]", __FILE__, __LINE__);
            break;
        }
        // Reads the rest
    }

    // Closes it, otherwise the rest would be read as the reply to the next command
    close();
    return QByteArray();
}

/*!
  Returns the length of the whole reply that begins with \a reply, or -1 if the
  first line has not been received yet.
*/
int64_t TMemcachedDriver::replyLength(const QByteArray &reply)
{
    int64_t len = reply.indexOf(Tf::CRLF);
    if (len < 0) {
        return -1;
    }

    len += 2;
    if (reply.startsWith("VALUE ")) {
        // VALUE <key> <flags> <bytes>\r\n<data block>\r\nEND\r\n
        int64_t bytes = reply.left(len - 2).split(' ').value(3).toLongLong();
        len += bytes + 2 + 5;
    }
    return len;
}

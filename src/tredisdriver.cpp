/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tfcore.h"
#include "tredisdriver.h"
#include "tsystemglobal.h"
#include "ttcpsocket.h"

constexpr int DEFAULT_PORT = 6379;


TRedisDriver::TRedisDriver() :
    TKvsDriver()
{
    _buffer.reserve(16 * 1024);
}


TRedisDriver::~TRedisDriver()
{
    close();
    delete _client;
}


bool TRedisDriver::isOpen() const
{
    return (_client) ? _client->state() == Tf::SocketState::Connected : false;
}


bool TRedisDriver::open(const QString &, const QString &, const QString &, const QString &host, uint16_t port, const QString &)
{
    if (isOpen()) {
        return true;
    }

    _host = (host.isEmpty()) ? "localhost" : host;
    _port = (port == 0) ? DEFAULT_PORT : port;
    tSystemDebug("Redis open host:{}  port:{}", _host, _port);

    delete _client;  // Disconnected one
    _client = new TTcpSocket;
    _client->setSocketOption(IPPROTO_TCP, TCP_NODELAY, 1);
    _client->connectToHost(_host, _port);

    bool ret = _client->waitForConnected(1000);
    if (ret) {
        tSystemDebug("Redis open successfully");
    } else {
        tSystemError("Redis open failed");
        close();
    }
    return ret;
}


void TRedisDriver::close()
{
    if (isOpen()) {
        _client->close();
    }
}


bool TRedisDriver::writeCommand(const QByteArray &command)
{
    bool ret = false;

    if (!isOpen()) [[unlikely]] {
        tSystemError("Not open Redis session  [{}:{}]", __FILE__, __LINE__);
        return ret;
    }

    int64_t len = _client->sendData(command);
    if (len < 0) {
        tSystemError("Socket send error  [{}:{}]", __FILE__, __LINE__);
    } else {
        ret = _client->waitForDataSent(5000);
    }
    return ret;
}


bool TRedisDriver::readReply()
{
    if (!isOpen()) {
        tSystemError("Not open Redis session  [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    if (!_client->waitForDataReceived(5000)) {
        tSystemWarn("Redis response timeout");
        return false;
    }

    int64_t recvlen = _client->receivedSize();
    if (recvlen <= 0) {
        tSystemError("Socket recv error  [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    auto len = _buffer.length();
    _buffer.resize(len + recvlen);
    _client->receiveData(_buffer.data() + len, recvlen);
    return true;
}


bool TRedisDriver::command(const QByteArray &cmd)
{
    QByteArrayList reqcmd = cmd.split(' ');
    reqcmd.removeAll("");
    QVariantList response;
    return request(reqcmd, response);
}


bool TRedisDriver::request(const QByteArrayList &command, QVariantList &response)
{
    if (!isOpen()) [[unlikely]] {
        tSystemError("Not open Redis session  [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    bool done = false;
    QByteArray str;
    QByteArray cmd = toMultiBulk(command);
    //tSystemDebug("Redis command: {}", cmd.data());

    if (!writeCommand(cmd)) {
        tSystemError("Redis write error  [{}:{}]", __FILE__, __LINE__);
        close();
        return false;
    }
    clearBuffer();

    for (;;) {
        if (!readReply()) {
            tSystemError("Redis read error   pos:{}  buflen:{}", _pos, _buffer.length());
            close();
            return false;
        }

        switch (_buffer[0]) {
        case Error:
            str = getLine(&done);
            tSystemError("Redis error response: {}", str);
            return false;
            break;

        case SimpleString:
            str = getLine(&done);
            tSystemDebug("Redis response: {}", str);
            break;

        case Integer: {
            _pos++;
            int num = getNumber(&done);
            if (done) {
                response << num;
            }
            break;
        }

        case BulkString:
            str = parseBulkString(&done);
            if (done) {
                response << str;
            }
            break;

        case Array:
            response = parseArray(&done);
            if (!done) {
                response.clear();
            }
            break;

        default:
            tSystemError("Invalid protocol: {:#x}  size:{}  [{}:{}]", _buffer.at(0), _buffer.length(), __FILE__, __LINE__);
            clearBuffer();
            close();
            return false;
        }

        if (done) {
            if (_pos < _buffer.length()) {
                tSystemError("Invalid format  [{}:{}]", __FILE__, __LINE__);
            }
            clearBuffer();
            break;
        }

        _pos = 0;
        // retry to read..
    }
    return true;
}


QByteArray TRedisDriver::getLine(bool *ok)
{
    int idx = _buffer.indexOf(Tf::CRLF, _pos);
    if (idx < 0) {
        *ok = false;
        return QByteArray();
    }

    QByteArray ret = _buffer.mid(_pos, idx);
    _pos = idx + 2;
    *ok = true;
    return ret;
}


QByteArray TRedisDriver::parseBulkString(bool *ok)
{
    QByteArray str;
    int startpos = _pos;

    Q_ASSERT((int)_buffer[_pos] == BulkString);
    _pos++;

    int len = getNumber(ok);
    if (*ok) {
        if (len < -1) {
            tSystemError("Invalid length: {}  [{}:{}]", len, __FILE__, __LINE__);
            *ok = false;
        } else if (len == -1) {
            // null string
            tSystemDebug("Null string parsed");
        } else {
            if (_buffer.length() >= _pos + 2 + len) {
                str = (len > 0) ? _buffer.mid(_pos, len) : QByteArray("");  // empty string, not null
                _pos += 2 + len;
            } else {
                *ok = false;  // Not received yet
                tSystemDebug("Bulk string not fully received yet: {}/{} bytes", (qint64)_buffer.length() - _pos, len + 2);
            }
        }
    }

    if (!*ok) {
        _pos = startpos;
        // continue
    }
    return str;
}


QVariantList TRedisDriver::parseArray(bool *ok)
{
    QVariantList lst;
    int startpos = _pos;
    *ok = false;

    Q_ASSERT((int)_buffer[_pos] == Array);
    _pos++;

    int count = getNumber(ok);
    while (*ok && lst.count() < count) {
        if (_pos >= _buffer.length()) {
            *ok = false;  // Not received yet
            break;
        }

        switch (_buffer[_pos]) {
        case BulkString: {
            auto str = parseBulkString(ok);
            if (*ok) {
                lst << str;
            }
            break;
        }

        case Integer: {
            _pos++;
            int num = getNumber(ok);
            if (*ok) {
                lst << num;
            }
            break;
        }

        case Array: {
            auto var = parseArray(ok);
            if (*ok) {
                lst << QVariant(var);
            }
            break;
        }

        default:
            tSystemError("Bad logic  [{}:{}]", __FILE__, __LINE__);
            *ok = false;
            break;
        }
    }

    if (!*ok) {
        _pos = startpos;
    }
    return lst;
}


int TRedisDriver::getNumber(bool *ok)
{
    int idx = _buffer.indexOf(Tf::CRLF, _pos);
    if (idx < 0) {
        *ok = false;
        return 0;
    }

    int num = _buffer.mid(_pos, idx - _pos).toInt();
    _pos = idx + 2;
    *ok = true;
    tSystemDebug("getNumber: {}", num);
    return num;
}


void TRedisDriver::clearBuffer()
{
    _buffer.resize(0);
    _pos = 0;
}


QByteArray TRedisDriver::toBulk(const QByteArray &data)
{
    QByteArray bulk("$");
    bulk += QByteArray::number(data.length());
    bulk += Tf::CRLF;
    bulk += data;
    bulk += Tf::CRLF;
    return bulk;
}


QByteArray TRedisDriver::toMultiBulk(const QByteArrayList &data)
{
    QByteArray mbulk("*");
    mbulk += QByteArray::number(data.count());
    mbulk += Tf::CRLF;
    for (auto &d : data) {
        mbulk += toBulk(d);
    }
    return mbulk;
}

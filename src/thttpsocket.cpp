/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "thttpsocket.h"
#include "tatomicptr.h"
#include "tfcore.h"
#include "tsystemglobal.h"
#include <QBuffer>
#include <QDir>
#include <TfCore>
#include <TAppSettings>
#include <TApplicationServerBase>
#include <THttpHeader>
#include <THttpResponse>
#include <THttpUtility>
#include <TTemporaryFile>
#include <chrono>
#include <ctime>
#include <thread>
#include <algorithm>
#include <cerrno>
#ifdef Q_OS_LINUX
#include <csignal>
#include <sys/sendfile.h>
#include <sys/socket.h>
#endif

constexpr uint READ_THRESHOLD_LENGTH = 4 * 1024 * 1024;  // bytes
constexpr int64_t WRITE_LENGTH = 1024 * 1024;
constexpr int WRITE_BUFFER_LENGTH = 256 * 1024;
constexpr int64_t JOIN_LENGTH = 64 * 1024;  // Sends the header and the body together up to this size
constexpr int SEND_TIMEOUT = 5000;  // msecs
#ifdef Q_OS_LINUX
constexpr int SEND_MORE = MSG_MORE;  // Not send a partial packet yet
#else
constexpr int SEND_MORE = 0;
#endif

/*!
  \class THttpSocket
  \brief The THttpSocket class provides a socket for the HTTP.
*/

THttpSocket::THttpSocket(QByteArray &readBuffer, TActionContext *context, QObject *parent) :
    QObject(parent),
    _readBuffer(readBuffer),
    _context(context)
{
    connect(this, SIGNAL(requestWrite(const QByteArray &)), this, SLOT(writeRawData(const QByteArray &)), Qt::QueuedConnection);
    _idleElapsed = Tf::getMSecsSinceEpoch();
}


THttpSocket::~THttpSocket()
{
    tSystemDebug("THttpSocket deleted  socket:{}", _socket);
    abort();
}


/*!
  Returns the request received entirely. The data after its body, which belongs to
  the next request (HTTP pipelining), is left in the buffer.
*/
THttpRequest THttpSocket::read()
{
    THttpRequest request;

    if (canReadRequest()) {
        if (_fileBuffer.isOpen()) {
            _fileBuffer.close();
            request = THttpRequest(_header, _fileBuffer.fileName(), peerAddress(), _context);
        } else {
            QByteArray body;
            int headidx = _readBuffer.indexOf(Tf::CRLFCRLF);
            if (headidx > 0) {
                body = _readBuffer.mid(headidx + 4, _header.contentLength());
                _readBuffer.remove(0, headidx + 4 + _header.contentLength());
            }
            request = THttpRequest(_header, body, peerAddress(), _context);
        }

        _lengthToRead = -1;
        _header.clear();
    }
    return request;
}


int64_t THttpSocket::write(const THttpHeader *header, QIODevice *body)
{
    if (body && !body->isOpen()) {
        if (!body->open(QIODevice::ReadOnly)) {
            Tf::warn("open failed");
            return -1;
        }
    }

    QByteArray data = header->toByteArray();
    if (!body) {
        return sendData(data.data(), data.size());
    }

    QBuffer *buffer = dynamic_cast<QBuffer *>(body);
    if (buffer && buffer->size() <= JOIN_LENGTH) {
        data += buffer->data();
        return sendData(data.data(), data.size());
    }

    // Writes HTTP header
    int64_t total = sendData(data.data(), data.size(), (body->size() > 0) ? SEND_MORE : 0);
    if (total < 0) {
        return -1;
    }

    // Writes body
    if (buffer) {
        int64_t len = sendData(buffer->data().data(), buffer->size());
        return (len < 0) ? -1 : total + len;
    }

#ifdef Q_OS_LINUX
    QFile *file = qobject_cast<QFile *>(body);
    if (file && file->handle() >= 0 && !file->isSequential()) {
        int64_t len = sendFile(file->handle(), file->pos(), file->size() - file->pos());
        return (len < 0) ? -1 : total + len;
    }
#endif

    QByteArray buf(WRITE_BUFFER_LENGTH, 0);
    int64_t readLen = 0;
    while ((readLen = body->read(buf.data(), buf.size())) > 0) {
        if (sendData(buf.data(), readLen) < 0) {
            return -1;
        }
        total += readLen;
    }
    return total;
}

// Waits until the socket buffer has space. Closes the socket if timed out.
bool THttpSocket::waitForSending()
{
    if (tf_poll_send(_socket, SEND_TIMEOUT) > 0) {
        return true;
    }
    tSystemWarn("Timed out sending data  [socket:{}]", _socket);
    abort();
    return false;
}

// Sends all the data. Returns -1 and closes the socket if failed.
int64_t THttpSocket::sendData(const char *data, int64_t size, int flags)
{
    if (_socket <= 0) [[unlikely]] {
        throw StandardException("Logic error", __FILE__, __LINE__);
    }

    int64_t total = 0;
    while (total < size) {
#ifdef Q_OS_WIN
        if (!waitForSending()) {
            return -1;
        }
#endif
        int64_t written = tf_send(_socket, data + total, std::min(size - total, WRITE_LENGTH), flags);
        if (written > 0) {
            total += written;
            continue;
        }
#ifndef Q_OS_WIN
        if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            // Socket buffer is full
            if (!waitForSending()) {
                return -1;
            }
            continue;
        }
#endif
        Tf::warn("socket write error: total:{} ({})  data length:{}", total, written, size);
        abort();
        return -1;
    }

    _idleElapsed = Tf::getMSecsSinceEpoch();
    return total;
}

#ifdef Q_OS_LINUX
namespace {
// Blocks SIGPIPE in the current thread, because sendfile() has no flag such as MSG_NOSIGNAL
class SigPipeBlocker {
public:
    SigPipeBlocker()
    {
        sigemptyset(&_sigpipe);
        sigaddset(&_sigpipe, SIGPIPE);
        pthread_sigmask(SIG_BLOCK, &_sigpipe, &_original);
    }

    ~SigPipeBlocker()
    {
        if (!sigismember(&_original, SIGPIPE)) {
            // Discards the pending signal, otherwise it is delivered when unblocked
            const int err = errno;
            const timespec ts {0, 0};
            while (sigtimedwait(&_sigpipe, nullptr, &ts) < 0 && errno == EINTR) { }
            errno = err;
        }
        pthread_sigmask(SIG_SETMASK, &_original, nullptr);
    }

private:
    sigset_t _sigpipe;
    sigset_t _original;

    T_DISABLE_COPY(SigPipeBlocker)
    T_DISABLE_MOVE(SigPipeBlocker)
};
}

// Sends a file without copying it to the user space. Returns -1 and closes the socket if failed.
int64_t THttpSocket::sendFile(int fd, int64_t offset, int64_t size)
{
    SigPipeBlocker blocker;
    off_t pos = offset;
    const int64_t end = offset + size;

    while (pos < end) {
        ssize_t len = ::sendfile(_socket, fd, &pos, std::min(end - (int64_t)pos, WRITE_LENGTH));
        if (len > 0 || (len < 0 && errno == EINTR)) {
            continue;
        }
        if (len < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            // Socket buffer is full
            if (!waitForSending()) {
                return -1;
            }
            continue;
        }
        // Error, or the file was truncated if 0
        Tf::warn("sendfile error: {}  sent:{}  size:{}", (len < 0) ? strerror(errno) : "truncated", pos - offset, size);
        abort();
        return -1;
    }

    _idleElapsed = Tf::getMSecsSinceEpoch();
    return size;
}
#endif


int THttpSocket::readRawData(char *data, int size, int msecs)
{
    if (_socket <= 0) [[unlikely]] {
        throw StandardException("Logic error", __FILE__, __LINE__);
    }

    int res = tf_poll_recv(_socket, msecs);
    if (res < 0) {
        tSystemError("socket poll error");
        abort();
        return -1;
    }

    if (!res) {
        // timeout
        return 0;
    }

    int len = tf_recv(_socket, data, size);
    if (len < 0) {
        abort();
        return -1;
    }

    if (len == 0) {
        tSystemDebug("Disconnected from remote host  [socket:{}]", _socket);
        abort();
        return 0;
    }

    _idleElapsed = Tf::getMSecsSinceEpoch();
    return len;
}


void THttpSocket::writeRawDataFromWebSocket(const QByteArray &data)
{
    emit requestWrite(data);
}


int64_t THttpSocket::writeRawData(const char *data, int64_t size)
{
    return sendData(data, size);
}


int64_t THttpSocket::writeRawData(const QByteArray &data)
{
    return writeRawData(data.data(), data.size());
}


bool THttpSocket::waitForReadyReadRequest(int msecs)
{
    static const int64_t systemLimitBodyBytes = Tf::appSettings()->value(Tf::LimitRequestBody).toLongLong();

    int64_t len = 0;
    // The next request may have been received together with the previous one (HTTP pipelining)
    const bool received = (_lengthToRead < 0 && _readBuffer.contains(Tf::CRLFCRLF));

    if (!received) {
        // remove() may leave a space at the beginning, which capacity() includes. reserve() removes it.
        _readBuffer.reserve(_readBuffer.capacity());
        int64_t buflen = _readBuffer.capacity() - _readBuffer.size();
        len = readRawData(_readBuffer.data() + _readBuffer.size(), buflen, msecs);
    }

    if (len < 0) {
        setSocketDescriptor(_socket, QAbstractSocket::ClosingState);
        return false;
    }

    if (len > 0 || received) {
        _readBuffer.resize(_readBuffer.size() + len);

        if (_lengthToRead > 0) {
            // Writes to buffer
            if (_fileBuffer.isOpen()) {
                const int64_t bodylen = std::min((int64_t)_readBuffer.size(), _lengthToRead);
                if (_fileBuffer.write(_readBuffer.data(), bodylen) < 0) {
                    throw RuntimeException(QLatin1String("write error: ") + _fileBuffer.fileName(), __FILE__, __LINE__);
                }
                _lengthToRead -= bodylen;
                _readBuffer.remove(0, bodylen);
            } else {
                _lengthToRead = std::max(_lengthToRead - len, (int64_t)0);
            }

        } else if (_lengthToRead < 0) {
            // Ignores empty lines before the request line (RFC 9112, section 2.2)
            while (_readBuffer.startsWith("\r\n")) {
                _readBuffer.remove(0, 2);
            }

            int idx = _readBuffer.indexOf(Tf::CRLFCRLF);
            if (idx > 0) {
                if (_header.isEmpty()) {
                    _header = THttpRequestHeader{_readBuffer};
                }

                if (int status = THttpUtility::validateRequestHeader(_header); status) [[unlikely]] {
                    throw ClientErrorException(status);
                }

                if (systemLimitBodyBytes > 0 && _header.contentLength() > systemLimitBodyBytes) [[unlikely]] {
                    throw ClientErrorException((int)Tf::StatusCode::RequestEntityTooLarge);  // Request Entity Too Large
                }

                _lengthToRead = std::max(_header.contentLength() - ((int64_t)_readBuffer.length() - idx - 4), (int64_t)0);

                if (_header.contentLength() > READ_THRESHOLD_LENGTH || (_header.contentLength() > 0 && _header.contentType().trimmed().startsWith("multipart/form-data"))) {
                    // Writes to file buffer
                    if (!_fileBuffer.open()) [[unlikely]] {
                        throw RuntimeException(QLatin1String("temporary file open error: ") + _fileBuffer.fileTemplate(), __FILE__, __LINE__);
                    }
                    _fileBuffer.resize(0);  // truncate
                    const int64_t bodylen = std::min((int64_t)_readBuffer.length() - idx - 4, _header.contentLength());
                    if (bodylen > 0) {
                        tSystemDebug("fileBuffer name: {}", _fileBuffer.fileName());
                        if (_fileBuffer.write(_readBuffer.data() + idx + 4, bodylen) < 0) {
                            throw RuntimeException(QLatin1String("write error: ") + _fileBuffer.fileName(), __FILE__, __LINE__);
                        }
                    }
                    _readBuffer.remove(0, idx + 4 + bodylen);
                } else {
                    // Memory buffer
                    if (_lengthToRead > 0) {
                        _readBuffer.reserve((idx + 4 + _header.contentLength()) * 1.1);
                    }
                }
            } else {
                if (_readBuffer.size() > 16 * 1024) {  // Header size over 16KB
                    throw ClientErrorException((int)Tf::StatusCode::RequestHeaderFieldsTooLarge);  // Request Header Fields Too Large
                }

                if (_readBuffer.size() > _readBuffer.capacity() * 0.8) {
                    _readBuffer.reserve(_readBuffer.capacity() * 2);
                }
            }
        } else {
            // do nothing
        }
    }
    return canReadRequest();
}


void THttpSocket::setSocketDescriptor(qintptr socketDescriptor, QAbstractSocket::SocketState socketState)
{
    _socket = socketDescriptor;
    _state = socketState;

    if (_socket > 0) {
        auto peerInfo = TApplicationServerBase::getPeerInfo(_socket);
        _peerAddr = peerInfo.first;
        _peerPort = peerInfo.second;
    }
}


void THttpSocket::abort()
{
    if (_socket > 0) {
        tf_close_socket(_socket);
        tSystemDebug("Closed socket : {}", _socket);
        setSocketDescriptor(0, QAbstractSocket::ClosingState);
    } else {
        _state = QAbstractSocket::UnconnectedState;
    }
}


void THttpSocket::deleteLater()
{
    QObject::deleteLater();
}

/*!
  Returns the number of seconds of idle time.
*/
int THttpSocket::idleTime() const
{
    return (Tf::getMSecsSinceEpoch() - _idleElapsed) / 1000;
}

/*!
  Returns true if a HTTP request was received entirely; otherwise
  returns false.
  \fn bool THttpSocket::canReadRequest() const
*/

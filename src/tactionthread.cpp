/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tfcore.h"
#include "thttpsocket.h"
#include "tsessionmanager.h"
#include "tsystemglobal.h"
#include "twebsocket.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <TActionThread>
#include <TAppSettings>
#include <TApplicationServerBase>
#include <THttpRequest>
#include <TSession>
#include <TWebApplication>
#include <atomic>

constexpr int RECV_BUF_SIZE = 8 * 1024;
constexpr int LINGER_TIMEOUT = 2 * 1000;  // msecs
#ifdef Q_OS_WIN
constexpr int SHUTDOWN_SEND = SD_SEND;
#else
constexpr int SHUTDOWN_SEND = SHUT_WR;
#endif

namespace {
std::atomic<int> threadCounter(0);
std::atomic<bool> stopping(false);  // The server is stopping
}


int TActionThread::threadCount()
{
    return threadCounter.load();
}


/*!
  Waits for the threads to finish the requests in progress, up to \a msec
  milliseconds. Connections waiting for the next request are closed soon. Call
  this only when the server stops. Returns true if all the threads finished.
*/
bool TActionThread::waitForAllDone(int msec)
{
    stopping = true;

    int cnt;
    QElapsedTimer time;
    time.start();

    while ((cnt = threadCount()) > 0) {
        if (time.elapsed() > msec) {
            break;
        }

        Tf::msleep(5);
        qApp->processEvents();
    }
    tSystemDebug("waitForAllDone : remaining:{}", cnt);
    return cnt == 0;
}

/*!
  \class TActionThread
  \brief The TActionThread class provides a thread context.
*/

TActionThread::TActionThread(int socket, int maxThreads) :
    QThread(),
    TActionContext(),
    _maxThreads(maxThreads)
{
    TActionContext::_socketDesc = socket;
    _readBuffer.reserve(RECV_BUF_SIZE);
}


TActionThread::~TActionThread()
{
    if (_httpSocket) {
        _httpSocket->deleteLater();
    }

    if (TActionContext::_socketDesc > 0) {
        tf_close_socket(TActionContext::_socketDesc);
    }
}


void TActionThread::setSocketDescriptor(qintptr socket)
{
    if (TActionContext::_socketDesc > 0) {
        tSystemWarn("Socket still open : {}   [{}:{}]", TActionContext::_socketDesc, __FILE__, __LINE__);
        tf_close_socket(TActionContext::_socketDesc);
    }
    TActionContext::_socketDesc = socket;
}


void TActionThread::run()
{
    class Counter {
        std::atomic<int> &_num;

    public:
        Counter(std::atomic<int> &n) :
            _num(n) { _num++; }
        ~Counter() { _num--; }
    };

    Counter counter(threadCounter);
    QEventLoop eventLoop;
    _httpSocket = new THttpSocket(_readBuffer, this);
    if (TActionContext::_socketDesc > 0) {
        _httpSocket->setSocketDescriptor(TActionContext::_socketDesc, QAbstractSocket::ConnectedState);
    }
    TActionContext::_socketDesc = 0;
    TDatabaseContext::setCurrentDatabaseContext(this);
    bool rejected = false;

    try {
        for (;;) {
            THttpRequest request = readRequest(_httpSocket);
            //tSystemDebug("HTTP request count: {}", (qint64)requests.count());

            if (request.isEmpty()) {
                break;
            }

            // WebSocket?
            QByteArray connectionHeader = request.header().rawHeader(QByteArrayLiteral("Connection")).toLower();
            if (connectionHeader.contains("upgrade")) {
                QByteArray upgradeHeader = request.header().rawHeader(QByteArrayLiteral("Upgrade")).toLower();
                tSystemDebug("Upgrade: {}", (const char*)upgradeHeader.data());
                if (upgradeHeader == "websocket") {
                    // Switch to WebSocket
                    if (!handshakeForWebSocket(request.header())) {
                        goto socket_error;
                    }
                }
                goto socket_cleanup;
            }

            _keepAlive = (keepAliveTimeout() > 0 && isKeepAliveRequested(request.header()));
            if (threadCount() >= _maxThreads && _maxThreads > 0) {
                // Do not keep-alive
                _keepAlive = false;
            }
            if (stopping) [[unlikely]] {
                _keepAlive = false;
            }

            TActionContext::execute(request);

            if (!_keepAlive) {
                break;
            }

            if (_httpSocket->state() != QAbstractSocket::ConnectedState) {
                goto receive_end;
            }
        }

    } catch (ClientErrorException &e) {
        Tf::warn("Caught ClientErrorException: status code:{}", e.statusCode());
        tSystemWarn("Caught ClientErrorException: status code:{}", e.statusCode());
        _keepAlive = false;
        THttpResponseHeader header;
        TActionContext::writeResponse((Tf::StatusCode)e.statusCode(), header);
        rejected = true;
    } catch (std::exception &e) {
        Tf::error("Caught Exception: {}", e.what());
        tSystemError("Caught Exception: {}", e.what());
        _keepAlive = false;
        THttpResponseHeader header;
        TActionContext::writeResponse(Tf::StatusCode::InternalServerError, header);
        rejected = true;
    }

    // Lingering close. The rest of the request may not have been read. If the socket is
    // closed with unread data, RST is sent and the client may lose the response.
    if (rejected && _httpSocket->state() == QAbstractSocket::ConnectedState) {
        ::shutdown(_httpSocket->socketDescriptor(), SHUTDOWN_SEND);
        QElapsedTimer timer;
        timer.start();
        QByteArray discard(RECV_BUF_SIZE, Qt::Uninitialized);
        for (int64_t msecs = LINGER_TIMEOUT; msecs > 0; msecs = LINGER_TIMEOUT - timer.elapsed()) {
            if (_httpSocket->readRawData(discard.data(), discard.size(), msecs) <= 0) {
                break;
            }
        }
    }

receive_end:
    closeSocket();  // disconnect

socket_cleanup:
    // For cleanup
    while (eventLoop.processEvents()) {
    }

socket_error:
    TActionContext::_socketDesc = 0;
    TActionContext::release();
    TDatabaseContext::setCurrentDatabaseContext(nullptr);
    _httpSocket->deleteLater();
    _httpSocket = nullptr;
    _readBuffer.resize(0);
}


void TActionThread::emitError(int socketError)
{
    emit error(socketError);
}


THttpRequest TActionThread::readRequest(THttpSocket *socket)
{
    for (;;) {
        if (socket->waitForReadyReadRequest(500)) {
            return socket->read();
        }

        if (socket->state() != QAbstractSocket::ConnectedState) {
            break;
        }

        if (stopping && socket->_lengthToRead < 0 && socket->_readBuffer.isEmpty()) [[unlikely]] {
            break;  // No request is being received
        }

        // Check idle timeout
        if (keepAliveTimeout() > 0 && socket->idleTime() >= keepAliveTimeout()) {
            tSystemWarn("Reading a socket timed out after {} seconds. Descriptor:{}", keepAliveTimeout(), (int)socket->socketDescriptor());
            break;
        }
    }

    socket->abort();
    return THttpRequest();
}


int64_t TActionThread::writeResponse(THttpResponseHeader &header, QIODevice *body)
{
    if (_immediateResponse) {
        _keepAlive = false;  // Closed after the response
    }

    if (_keepAlive) {
        header.setRawHeader(QByteArrayLiteral("Connection"), QByteArrayLiteral("Keep-Alive"));
    } else {
        header.setRawHeader(QByteArrayLiteral("Connection"), QByteArrayLiteral("close"));
    }
    return _httpSocket->write(static_cast<THttpHeader *>(&header), body);
}


void TActionThread::closeSocket()
{
    _httpSocket->abort();
}


bool TActionThread::handshakeForWebSocket(const THttpRequestHeader &header)
{
    if (!TWebSocket::searchEndpoint(header)) {
        return false;
    }

    // Switch to WebSocket
    int sd = TApplicationServerBase::duplicateSocket(_httpSocket->socketDescriptor());
    TWebSocket *ws = new TWebSocket(sd, _httpSocket->peerAddress(), header);
    connect(ws, SIGNAL(disconnected()), ws, SLOT(deleteLater()));
    ws->moveToThread(Tf::app()->thread());

    // WebSocket opening
    TSession session;
    QByteArray sessionId = header.cookie(TSession::sessionName());
    if (!sessionId.isEmpty()) {
        // Finds a session
        session = TSessionManager::instance().findSession(sessionId);
    }

    ws->startWorkerForOpening(session);
    return true;
}

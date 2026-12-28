/* Copyright (c) 2026, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "turingwebsocket.h"
#include "tpublisher.h"
#include "tsessionmanager.h"
#include "tthreadpoolawaiter.h"
#include "turingawaiter.h"
#include "twebsocketframe.h"
#include "twebsocketworker.h"
#include <QElapsedTimer>
#include <QMutexLocker>
#include <QTimerEvent>
#include <TSession>
#include <TSystemGlobal>
#include <TWebApplication>
#include <utility>
#include <sys/socket.h>

constexpr int64_t RECV_LENGTH = 16 * 1024;
constexpr int CLOSE_TIMEOUT = 3 * 1000;  // msecs, to wait for the peer to close
constexpr int LINGER_TIMEOUT = 2 * 1000;  // msecs


//
// Owns the object in the coroutine
//
class TUringWebSocket::Holder {
public:
    explicit Holder(TUringWebSocket *socket) :
        _socket(socket)
    {
        TUringServer::instance()->_webSockets.insert(_socket);
    }

    ~Holder()
    {
        TUringServer::instance()->_webSockets.erase(_socket);
        tf_close_socket(_socket->_sd);
        _socket->_closing = true;
        _socket->deleteLater();  // Belongs to the main thread
    }

private:
    TUringWebSocket *_socket {nullptr};

    T_DISABLE_COPY(Holder)
    T_DISABLE_MOVE(Holder)
};

//
// Waits for data to send. Returns empty data at the end.
//
class TUringWebSocket::NextData {
public:
    explicit NextData(TUringWebSocket *socket) :
        _socket(socket) { }

    bool await_ready() const noexcept { return false; }

    bool await_suspend(Handle handle)
    {
        QMutexLocker locker(&_socket->_mutex);
        if (!_socket->_sendQueue.isEmpty() || _socket->_finishing) {
            return false;
        }
        _socket->_writer = handle;
        return true;
    }

    QByteArray await_resume()
    {
        QMutexLocker locker(&_socket->_mutex);
        return std::exchange(_socket->_sendQueue, QByteArray());
    }

private:
    TUringWebSocket *_socket {nullptr};
};

//
// Waits for the end of startWriting()
//
class TUringWebSocket::WritingFinished {
public:
    explicit WritingFinished(TUringWebSocket *socket) :
        _socket(socket) { }

    bool await_ready() const noexcept { return _socket->_writingFinished; }
    void await_suspend(Handle handle) noexcept { _socket->_reader = handle; }
    void await_resume() const noexcept { }

private:
    TUringWebSocket *_socket {nullptr};
};


TUringWebSocket::TUringWebSocket(int socketDescriptor, const THttpRequestHeader &header) :
    QObject(),
    TAbstractWebSocket(header),
    _sd(socketDescriptor)
{
    // The event loop thread of io_uring does not process events of Qt, such as timers
    moveToThread(Tf::app()->thread());
}


TUringWebSocket::~TUringWebSocket()
{
    if (_opened) {
        // Remains subscribed if onClose() threw an exception
        TPublisher::instance()->unsubscribeFromAll(this);
    }
}


void TUringWebSocket::sendTextForPublish(const QString &text, const QObject *except)
{
    if (except != this) {
        sendText(text);
    }
}


void TUringWebSocket::sendBinaryForPublish(const QByteArray &binary, const QObject *except)
{
    if (except != this) {
        sendBinary(binary);
    }
}

//
// Coroutine that receives frames until the connection is closed
//
TUringTask TUringWebSocket::start(int socketDescriptor, THttpRequestHeader header, QByteArray received)
{
    auto *socket = new TUringWebSocket(socketDescriptor, header);
    Holder holder {socket};  // Must be the first, closes the socket at the last
    bool disconnected = false;  // By the peer

    socket->startWriting();

    // Must not leave here by an exception, because startWriting() is using the object
    try {
        TThreadPoolAwaiter opening([socket] { return socket->executeOpening(); });
        socket->_opened = co_await opening;

        if (socket->_opened && TUringServer::instance()->isStopping()) {
            socket->closeByServer();
        }

        while (socket->_opened) {
            if (!received.isEmpty()) {
                QList<QPair<int, QByteArray>> messages;
                bool valid = (socket->parse(received) >= 0);
                valid &= socket->takeMessages(messages);  // Including the messages before the invalid frame

                if (!messages.isEmpty()) {
                    TThreadPoolAwaiter receiving([socket, &messages] { socket->executeReceiving(messages); });
                    co_await receiving;
                }

                if (!valid) {
                    tSystemWarn("WebSocket protocol error  fd:{}", socketDescriptor);
                    socket->sendClose(Tf::ProtocolError);
                    break;
                }
            }

            if (socket->_closing.load()) {
                // Received a close frame. Does nothing here if the endpoint has already replied.
                socket->sendClose(Tf::GoingAway);
                break;
            }

            if (socket->isFinishing()) {
                break;
            }

            received.reserve(received.size() + RECV_LENGTH);
            int len = co_await AsyncRecv(socketDescriptor, received.data() + received.size(), RECV_LENGTH, 0);
            if (len <= 0) {
                tSystemDebug("WebSocket disconnected  fd:{} res:{}", socketDescriptor, len);
                disconnected = true;
                break;
            }
            received.resize(received.size() + len);
        }
    } catch (const std::exception &e) {
        tSystemError("Caught Exception: {}  [{}:{}]", e.what(), __FILE__, __LINE__);
        Tf::error("Caught Exception: {}", e.what());
    } catch (...) {
        tSystemError("Caught an unknown exception  [{}:{}]", __FILE__, __LINE__);
    }

    try {
        if (socket->_opened && !socket->_closing.load()) {
            TThreadPoolAwaiter closing([socket] { socket->executeClosing(); });
            co_await closing;
        }
    } catch (...) {
        tSystemError("Caught an exception on closing  [{}:{}]", __FILE__, __LINE__);
    }

    // Sends the rest of the data
    socket->finishWriting();
    co_await WritingFinished(socket);

    // Lingering close. If the socket is closed with unread data, RST is sent and the peer
    // may lose the close frame.
    if (!disconnected && !socket->_sendFailed) {
        QElapsedTimer timer;
        timer.start();
        received = QByteArray(RECV_LENGTH, Qt::Uninitialized);
        for (int64_t msecs = LINGER_TIMEOUT; msecs > 0; msecs = LINGER_TIMEOUT - timer.elapsed()) {
            if (co_await AsyncRecv(socketDescriptor, received.data(), received.size(), msecs) <= 0) {
                break;
            }
        }
    }
}

//
// Coroutine that sends the queued data until finishWriting() is called
//
TUringTask TUringWebSocket::startWriting()
{
    for (;;) {
        const QByteArray data = co_await NextData(this);
        if (data.isEmpty()) {
            break;
        }

        const int64_t len = co_await AsyncSend(_sd, data.constData(), data.length());
        if (len != data.length()) {
            tSystemWarn("WebSocket send error  fd:{} res:{}", _sd, len);
            _sendFailed = true;
            finishWriting();
            ::shutdown(_sd, SHUT_RDWR);  // Completes the recv request
            break;
        }

        if (_closeSent.load()) {
            startCloseTimer();
        }
    }

    if (!_sendFailed) {
        ::shutdown(_sd, SHUT_WR);
        startCloseTimer();
    }

    _writingFinished = true;
    if (_reader) {
        // Not resumes it here, because it deletes this object
        TUringServer::instance()->addResumeHandle(_reader);
    }
}


void TUringWebSocket::timerEvent(QTimerEvent *event)
{
    if (_keepAliveTimer && event->timerId() == _keepAliveTimer->timerId()) {
        sendPing();
    } else {
        QObject::timerEvent(event);
    }
}


int64_t TUringWebSocket::writeRawData(const QByteArray &data)
{
    Handle writer;
    {
        QMutexLocker locker(&_mutex);
        if (_finishing || _closeQueued || data.isEmpty()) {
            return 0;
        }

        if (_handshaked) {
            _closeQueued = ((data[0] & 0x0F) == TWebSocketFrame::Close);
        }
        _handshaked = true;  // The first data is the handshake response
        _sendQueue += data;
        writer = std::exchange(_writer, nullptr);
    }

    if (writer) {
        TUringServer::instance()->addResumeHandle(writer);
    }
    return data.length();
}

//
// Disconnects after sending the queued data
//
void TUringWebSocket::disconnect()
{
    finishWriting();
    stopKeepAlive();
}


void TUringWebSocket::finishWriting()
{
    Handle writer;
    {
        QMutexLocker locker(&_mutex);
        _finishing = true;
        writer = std::exchange(_writer, nullptr);
    }

    if (writer) {
        TUringServer::instance()->addResumeHandle(writer);
    }
}


bool TUringWebSocket::isFinishing() const
{
    QMutexLocker locker(&_mutex);
    return _finishing;
}

//
// Starts the closing handshake on shutdown
//
void TUringWebSocket::closeByServer()
{
    if (_opened) {  // Otherwise called again after opening
        sendClose(Tf::GoingAway);
        startCloseTimer();
    }
}


void TUringWebSocket::startCloseTimer()
{
    if (!_closeDeadline) {
        _closeDeadline = Tf::getMSecsSinceEpoch() + CLOSE_TIMEOUT;
    }
}

//
// Disconnects if the peer does not close the connection in time
//
void TUringWebSocket::checkTimeout()
{
    if (_closeDeadline > 0 && (int64_t)Tf::getMSecsSinceEpoch() > _closeDeadline) {
        ::shutdown(_sd, SHUT_RDWR);  // Completes the requests
    }
}

//
// Takes the completed messages out of the frames. Returns false on protocol error.
//
bool TUringWebSocket::takeMessages(QList<QPair<int, QByteArray>> &messages)
{
    while (!_frames.isEmpty() && _frames.first().state() == TWebSocketFrame::ProcessingState::Completed) {
        if (_frames.first().opCode() == TWebSocketFrame::Continuation) {
            return false;  // No message to continue
        }

        // Searches the final frame. Control frames are not in the fragmented frames, see parse().
        qsizetype count = 0;
        for (const auto &frame : std::as_const(_frames)) {
            if (frame.state() != TWebSocketFrame::ProcessingState::Completed) {
                return true;  // Needs more data
            }
            if (count > 0 && frame.opCode() != TWebSocketFrame::Continuation) {
                return false;  // Other message in the fragmented message
            }
            count++;
            if (frame.isFinalFrame()) {
                break;
            }
        }

        if (!_frames[count - 1].isFinalFrame()) {
            return true;  // Needs more frames
        }

        const int opCode = _frames.first().opCode();
        QByteArray payload;
        for (qsizetype i = 0; i < count; i++) {
            payload += _frames.takeFirst().payload();
        }
        messages << qMakePair(opCode, payload);

        if (opCode == TWebSocketFrame::Close) {
            _frames.clear();  // Ignores the frames after the close frame
            break;
        }
    }
    return true;
}


namespace {
// Sets the database context of the current thread
class DatabaseContextSetter {
public:
    explicit DatabaseContextSetter(TDatabaseContext *context) :
        _context(context)
    {
        TDatabaseContext::setCurrentDatabaseContext(_context);
    }

    ~DatabaseContextSetter()
    {
        _context->release();
        TDatabaseContext::setCurrentDatabaseContext(nullptr);
    }

private:
    TDatabaseContext *_context {nullptr};

    T_DISABLE_COPY(DatabaseContextSetter)
    T_DISABLE_MOVE(DatabaseContextSetter)
};
}

//
// Returns true if the handshake succeeded
//
bool TUringWebSocket::executeOpening()
{
    if (!searchEndpoint(_reqHeader)) {
        return false;
    }

    TWebSocketWorker worker(TWebSocketWorker::RunMode::Opening, this, _reqHeader.path());
    DatabaseContextSetter setter(&worker);

    TSession session;
    const QByteArray sessionId = _reqHeader.cookie(TSession::sessionName());
    if (!sessionId.isEmpty()) {
        session = TSessionManager::instance().findSession(sessionId);
    }
    worker.setSession(session);
    worker.run();  // In the current thread

    // Not handshaked if the endpoint rejected it or threw an exception
    QMutexLocker locker(&_mutex);
    return _handshaked;
}


void TUringWebSocket::executeReceiving(const QList<QPair<int, QByteArray>> &messages)
{
    TWebSocketWorker worker(TWebSocketWorker::RunMode::Receiving, this, _reqHeader.path());
    DatabaseContextSetter setter(&worker);
    worker.setPayloads(messages);
    worker.run();  // In the current thread
}


void TUringWebSocket::executeClosing()
{
    TWebSocketWorker worker(TWebSocketWorker::RunMode::Closing, this, _reqHeader.path());
    DatabaseContextSetter setter(&worker);
    worker.run();  // In the current thread
}

#pragma once
#include "tabstractwebsocket.h"
#include "turingserver.h"
#include <QList>
#include <QMutex>
#include <QObject>
#include <QPair>
#include <TGlobal>
#include <THttpRequestHeader>
#include <coroutine>

class TWebSocketFrame;
class TWebSocketWorker;


//
// WebSocket of the io_uring server. Two coroutines serve a connection; start() receives frames
// and executes the endpoint in the thread pool, and startWriting() sends the queued data.
//
class T_CORE_EXPORT TUringWebSocket : public QObject, public TAbstractWebSocket {
    Q_OBJECT
public:
    ~TUringWebSocket();

    // Starts serving. Takes the ownership of the socket. Must be called in the event loop thread.
    static TUringTask start(int socketDescriptor, THttpRequestHeader header, QByteArray received);

    void disconnect() override;
    qintptr socketDescriptor() const override { return _sd; }

public slots:
    // Called in the main thread by TPublisher
    void sendTextForPublish(const QString &text, const QObject *except);
    void sendBinaryForPublish(const QByteArray &binary, const QObject *except);

protected:
    QObject *thisObject() override { return this; }
    int64_t writeRawData(const QByteArray &data) override;  // Thread-safe
    QList<TWebSocketFrame> &websocketFrames() override { return _frames; }
    void timerEvent(QTimerEvent *event) override;  // Called in the main thread

private:
    using Handle = std::coroutine_handle<TUringTask::promise_type>;
    class Holder;
    class NextData;
    class WritingFinished;

    TUringWebSocket(int socketDescriptor, const THttpRequestHeader &header);

    // Called in the event loop thread
    TUringTask startWriting();
    void closeByServer();
    void checkTimeout();
    void startCloseTimer();
    bool takeMessages(QList<QPair<int, QByteArray>> &messages);

    // Called in a worker thread
    bool executeOpening();
    void executeReceiving(const QList<QPair<int, QByteArray>> &messages);
    void executeClosing();

    void finishWriting();
    bool isFinishing() const;

    const int _sd;
    QList<TWebSocketFrame> _frames;

    // Shared with the other threads
    mutable QMutex _mutex;
    QByteArray _sendQueue;
    Handle _writer;  // Not null while waiting for data
    bool _handshaked {false};  // The handshake response has been queued
    bool _closeQueued {false};  // No frame must be sent after the close frame
    bool _finishing {false};  // No more data after the queue

    // Accessed only in the event loop thread
    bool _opened {false};
    bool _sendFailed {false};
    bool _writingFinished {false};
    Handle _reader;  // Not null while waiting for the end of writing
    int64_t _closeDeadline {0};

    friend class TUringServer;
    T_DISABLE_COPY(TUringWebSocket)
    T_DISABLE_MOVE(TUringWebSocket)
};

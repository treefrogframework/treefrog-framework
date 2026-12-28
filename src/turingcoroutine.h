#pragma once
#include <QHostAddress>
#include <TGlobal>
#include <utility>


class TUringTask;


//
// Coroutine that serves a connection. The object is a local variable of the coroutine
// start(), so the socket is closed when the coroutine ends. Used only in the event loop thread.
//
class TUringCoroutine {
public:
    ~TUringCoroutine();

    static TUringTask start(int socketDescriptor);
    const QHostAddress &peerAddress() const { return _peer; }
    void closeIfWaitingRequest();
    int releaseSocket() { return std::exchange(_sd, 0); }  // The caller must close it

private:
    explicit TUringCoroutine(int socketDescriptor);

    int _sd {0};
    bool _waitingRequest {true};  // Has not received the whole header of a request
    QHostAddress _peer;

    T_DISABLE_COPY(TUringCoroutine)
    T_DISABLE_MOVE(TUringCoroutine)
};

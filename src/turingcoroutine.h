#pragma once
#include <QString>
#include <QHostAddress>


class TUringTask;


class TUringCoroutine {
public:
    explicit TUringCoroutine(int socketDescriptor);
    virtual ~TUringCoroutine();

    TUringTask start();
    QHostAddress peerAddress() const { return _peer; }
    void closeIfWaitingRequest();

private:
    int _sd {0};
    bool _waitingRequest {true};  // Has not received the whole header of a request
    QHostAddress _peer;
    QByteArray _response;
    QString _fileName;
};

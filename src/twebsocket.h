#pragma once
#include "tabstractwebsocket.h"
#include "tatomic.h"
#include <QByteArray>
#include <QList>
#include <QTcpSocket>
#include <TGlobal>

class TWebSocketFrame;
class TWebSocketWorker;
class TSession;
class THttpRequestHeader;


class T_CORE_EXPORT TWebSocket : public QTcpSocket, public TAbstractWebSocket {
    Q_OBJECT
public:
    TWebSocket(int socketDescriptor, const QHostAddress &address, const THttpRequestHeader &header, QObject *parent = 0);
    virtual ~TWebSocket();

    qintptr socketDescriptor() const override { return QTcpSocket::socketDescriptor(); }
    bool canReadRequest() const;
    void disconnect() override;
    static TAbstractWebSocket *searchSocket(qintptr socket);

public slots:
    void sendTextForPublish(const QString &text, const QObject *except);
    void sendBinaryForPublish(const QByteArray &binary, const QObject *except);
    void sendPong(const QByteArray &data = QByteArray());
    void readRequest();
    void releaseWorker();
    void sendRawData(const QByteArray &data);
    void close() override;
    void deleteLater();

protected:
    void startWorkerForOpening(const TSession &session);
    void startWorkerForClosing();
    virtual QObject *thisObject() override { return this; }
    virtual int64_t writeRawData(const QByteArray &data) override;
    virtual QList<TWebSocketFrame> &websocketFrames() override { return _frames; }
    void timerEvent(QTimerEvent *event) override;
    QList<TWebSocketFrame> _frames;

signals:
    void sendByWorker(const QByteArray &data);
    void disconnectByWorker();

private:
    void startWorker(TWebSocketWorker *worker);

    int _sid {0};
    QByteArray _recvBuffer;
    TAtomic<int> _myWorkerCounter {0};
    TAtomic<bool> _deleting {false};

    friend class TActionThread;
    T_DISABLE_COPY(TWebSocket)
    T_DISABLE_MOVE(TWebSocket)
};


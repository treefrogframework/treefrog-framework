#pragma once
#include <QObject>
#include <QSet>
#include <TGlobal>

class QLocalServer;
class QLocalSocket;


class SystemBusDaemon : QObject {
    Q_OBJECT
public:
    ~SystemBusDaemon();
    bool open();
    void close();

    static SystemBusDaemon *instance();
    static void instantiate();
    static void releaseResource(int64_t pid);

protected slots:
    void acceptConnection();
    void readSocket();
    void handleDisconnect();

private:
    QLocalServer *_localServer;
    QSet<QLocalSocket *> _socketSet;

    SystemBusDaemon();

    T_DISABLE_COPY(SystemBusDaemon)
    T_DISABLE_MOVE(SystemBusDaemon)
};


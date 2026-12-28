/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "systembusdaemon.h"
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <TWebApplication>
#include <tsystembus.h>

static SystemBusDaemon *systemBusDaemon = nullptr;
static int maxServers = 0;


#ifdef Q_OS_UNIX
static QString unixDomainServerDir()
{
    return QDir::cleanPath(QDir::tempPath()) + "/";
}
#endif

SystemBusDaemon::SystemBusDaemon() :
    QObject(), _localServer(new QLocalServer), _socketSet()
{
    connect(_localServer, SIGNAL(newConnection()), this, SLOT(acceptConnection()));
}


SystemBusDaemon::~SystemBusDaemon()
{
    delete _localServer;
}


bool SystemBusDaemon::open()
{
#ifdef Q_OS_UNIX
    // UNIX
    QFile file(unixDomainServerDir() + TSystemBus::connectionName());
    if (file.exists()) {
        file.remove();
        tSystemWarn("File removed for UNIX domain socket : {}", qUtf8Printable(file.fileName()));
    }
#endif

    bool ret = _localServer->listen(TSystemBus::connectionName());
    if (ret) {
        tSystemDebug("system bus open : {}", qUtf8Printable(_localServer->fullServerName()));
    } else {
        tSystemError("system bus open error  [{}:{}]", __FILE__, __LINE__);
    }
    return ret;
}


void SystemBusDaemon::close()
{
    QObject::disconnect(_localServer, nullptr, nullptr, nullptr);
    _localServer->close();

    for (auto *socket : _socketSet) {
        disconnect(socket, nullptr, nullptr, nullptr);
        socket->abort();
        delete socket;
    }

    tSystemDebug("close system bus daemon : {}", qUtf8Printable(_localServer->fullServerName()));
}


void SystemBusDaemon::acceptConnection()
{
    QLocalSocket *socket;
    while ((socket = _localServer->nextPendingConnection())) {
        tSystemDebug("acceptConnection");
        connect(socket, SIGNAL(readyRead()), this, SLOT(readSocket()));
        connect(socket, SIGNAL(disconnected()), this, SLOT(handleDisconnect()));
        _socketSet.insert(socket);
    }
}


void SystemBusDaemon::readSocket()
{
    const int HEADER_LEN = 5;
    tSystemDebug("SystemBusDaemon::readSocket");

    QLocalSocket *socket = dynamic_cast<QLocalSocket *>(sender());
    if (!socket) {
        return;
    }

    QByteArray buf = socket->readAll();
    tSystemDebug("SystemBusDaemon::read len : {}", (qint64)buf.size());
    if (maxServers <= 1) {
        // do nothing
        return;
    }

    uint8_t opcode;
    uint32_t length;

    for (;;) {
        QDataStream ds(buf);
        ds.setByteOrder(QDataStream::BigEndian);
        ds >> opcode >> length;

        if ((uint)buf.length() < length + HEADER_LEN) {
            if (!socket->waitForReadyRead(100)) {
                tSystemError("Manager frame too short  [{}:{}]", __FILE__, __LINE__);
                break;
            }
            buf += socket->readAll();
            continue;
        }

        length += HEADER_LEN;

        // Writes to other tfservers
        for (auto *tfserver : _socketSet) {
            if (tfserver != socket) {
                uint wrotelen = 0;
                for (;;) {
                    int len = tfserver->write(buf.data() + wrotelen, length - wrotelen);
                    if (len <= 0) {
                        tSystemError("PIPE write error  len:{} [{}:{}]", len, __FILE__, __LINE__);
                        break;
                    }

                    wrotelen += len;
                    if (wrotelen == length) {
                        break;
                    }

                    if (!tfserver->waitForBytesWritten(1000)) {
                        tSystemError("PIPE wait error  [{}:{}]", __FILE__, __LINE__);
                        break;
                    }
                }
            }
        }

        buf.remove(0, length);
        if (buf.isEmpty()) {
            break;
        }
    }
}


void SystemBusDaemon::handleDisconnect()
{
    QLocalSocket *socket = dynamic_cast<QLocalSocket *>(sender());
    if (socket) {
        _socketSet.remove(socket);
        disconnect(socket, nullptr, nullptr, nullptr);
        socket->deleteLater();
        tSystemDebug("disconnected local socket : {:#x}", (quint64)socket);
    }
}


SystemBusDaemon *SystemBusDaemon::instance()
{
    return systemBusDaemon;
}


void SystemBusDaemon::instantiate()
{
    if (!systemBusDaemon) {
        systemBusDaemon = new SystemBusDaemon;
        systemBusDaemon->open();

        maxServers = Tf::app()->maxNumberOfAppServers();
    }
}


void SystemBusDaemon::releaseResource(int64_t pid)
{
#ifdef Q_OS_UNIX
    // UNIX
    QFile file(unixDomainServerDir() + TSystemBus::connectionName(pid));
    if (file.exists()) {
        file.remove();
        tSystemWarn("File removed for UNIX domain socket : {}", qUtf8Printable(file.fileName()));
    }
#else
    Q_UNUSED(pid);
#endif
}

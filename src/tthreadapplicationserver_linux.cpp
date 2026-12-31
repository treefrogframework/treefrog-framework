/* Copyright (c) 2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tfcore_unix.h"
#include "tkvsdatabasepool.h"
#include "tpublisher.h"
#include "tsqldatabasepool.h"
#include "tcorspolicy.h"
#include "tsystemglobal.h"
#include <TActionThread>
#include <TAppSettings>
#include <TThreadApplicationServer>
#include <TWebApplication>
#include <thread>


TThreadApplicationServer::TThreadApplicationServer(int listeningSocket, QObject *parent) :
    QThread(parent),
    TApplicationServerBase(),
    _listenSocket(listeningSocket),
    _reloadTimer()
{
    _maxThreads = std::max(Tf::app()->maxNumberOfThreadsPerAppServer(), 1);

    // Thread pooling
    for (int i = 0; i < _maxThreads; i++) {
        TActionThread *thread = new TActionThread(0);
        connect(thread, &TActionThread::finished, [=]() {
            threadPool().push(thread);
        });
        threadPool().push(thread);
    }
}


bool TThreadApplicationServer::start(bool debugMode)
{
    if (QThread::isRunning()) {
        return true;
    }

    bool res = loadLibraries();
    if (!res) {
        if (debugMode) {
            tSystemError("Failed to load application libraries.");
            return false;
        } else {
            tSystemWarn("Failed to load application libraries.");
        }
    }

    if (_listenSocket <= 0) {
        tSystemError("Failed to set socket descriptor: {}", _listenSocket);
        return false;
    }

    // To work a timer in main thread
    TSqlDatabasePool::instance();
    TKvsDatabasePool::instance();

    if (Tf::app()->maxNumberOfAppServers() > 1) {
        // The system bus needs the event loop of the main thread to publish to other processes
        TPublisher::instance();
    }

    TCorsPolicy::instance();  // Checks the settings
    TStaticInitializeThread::exec();
    QThread::start();
    return true;
}


void TThreadApplicationServer::stop()
{
    if (!QThread::isRunning()) {
        return;
    }

    _stopFlag = true;
    QThread::wait();
    _listenSocket = 0;

    if (!isAutoReloadingEnabled()) {
        TActionThread::waitForAllDone(10000);
    }
    TStaticReleaseThread::exec();
}


void TThreadApplicationServer::run()
{
    constexpr int timeout = 500;  // msec
    struct pollfd pfd;

    while (_listenSocket > 0 && !_stopFlag) {
        pfd.fd = _listenSocket;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int ret = tf_poll(&pfd, 1, timeout);

        if (ret < 0) {
            tSystemError("poll error");
            break;
        }

        if (ret > 0 && (pfd.revents & POLLIN)) {
            int socketDescriptor = tf_accept4(_listenSocket, nullptr, nullptr, (SOCK_CLOEXEC | SOCK_NONBLOCK));
            if (socketDescriptor > 0) {
                tSystemDebug("incomingConnection  sd:{}  thread count:{}  max:{}", socketDescriptor, TActionThread::threadCount(), _maxThreads);
                std::optional<TActionThread*> thread;

                while (!(thread = threadPool().pop())) {
                    std::this_thread::yield();
                    Tf::msleep(1);
                }

                tSystemDebug("thread ptr: {}", (quint64)*thread);
                (*thread)->setSocketDescriptor(socketDescriptor);
                (*thread)->start();
            }
        }
    }
}

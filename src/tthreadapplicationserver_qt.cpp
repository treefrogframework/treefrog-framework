/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tpublisher.h"
#include "tcorspolicy.h"
#include "tsystemglobal.h"
#include <TActionThread>
#include <TAppSettings>
#include <TThreadApplicationServer>
#include <TWebApplication>
#include <thread>


TThreadApplicationServer::TThreadApplicationServer(int listeningSocket, QObject *parent) :
    QTcpServer(parent),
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

    Q_ASSERT(Tf::app()->multiProcessingModule() == TWebApplication::MultiProcessingModule::Thread);
}


bool TThreadApplicationServer::start(bool debugMode)
{
    if (isListening()) {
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

    if (_listenSocket <= 0 || !setSocketDescriptor(_listenSocket)) {
        tSystemError("Failed to set socket descriptor: {}", _listenSocket);
        return false;
    }

    if (Tf::app()->maxNumberOfAppServers() > 1) {
        // The system bus needs the event loop of the main thread to publish to other processes
        TPublisher::instance();
    }

    TCorsPolicy::instance();  // Checks the settings
    TStaticInitializeThread::exec();
    return true;
}


void TThreadApplicationServer::stop()
{
    if (!isListening()) {
        return;
    }

    QTcpServer::close();
    _listenSocket = 0;

    if (!isAutoReloadingEnabled()) {
        TActionThread::waitForAllDone(10000);
    }
    TStaticReleaseThread::exec();
}


void TThreadApplicationServer::incomingConnection(qintptr socketDescriptor)
{
    tSystemDebug("incomingConnection  sd:{}  thread count:{}  max:{}", (qint64)socketDescriptor, TActionThread::threadCount(), _maxThreads);
    std::optional<TActionThread *> thread;

    while (!((thread = threadPool().pop()) && thread)) {
        std::this_thread::yield();
        //qApp->processEvents(QEventLoop::ExcludeSocketNotifiers);
        Tf::msleep(1);
    }
    tSystemDebug("thread ptr: {}", (uint64_t)*thread);
    (*thread)->setSocketDescriptor(socketDescriptor);
    (*thread)->start();
}

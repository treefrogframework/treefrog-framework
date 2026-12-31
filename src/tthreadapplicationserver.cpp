/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include <QPointer>
#include <TActionThread>
#include <TThreadApplicationServer>
#include <TWebApplication>


/*!
  \class TThreadApplicationServer
  \brief The TThreadApplicationServer class provides functionality common to
  an web application server for thread.
*/

TLockStack<TActionThread *> &TThreadApplicationServer::threadPool()
{
    static TLockStack<TActionThread *> threadPool;
    return threadPool;
}


void TThreadApplicationServer::setAutoReloadingEnabled(bool enable)
{
    if (enable) {
        _reloadTimer.start(500, this);
    } else {
        _reloadTimer.stop();
    }
}


bool TThreadApplicationServer::isAutoReloadingEnabled()
{
    return _reloadTimer.isActive();
}


void TThreadApplicationServer::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != _reloadTimer.timerId()) {
        QObject::timerEvent(event);
    } else {
        if (newerLibraryExists()) {
            tSystemInfo("Detect new library of application. Reloading the libraries.");
            Tf::app()->exit(127);
        }
    }
}

/*!
  Returns the server of this process, which is created with the \a listeningSocket
  and the \a parent by the first call. The parent owns the server. If it's not
  specified, the server isn't deleted until the process ends.
*/
TThreadApplicationServer *TThreadApplicationServer::instance(int listeningSocket, QObject *parent)
{
    static QPointer<TThreadApplicationServer> instance;  // Not a smart pointer to own it, or it would be deleted twice
    static std::once_flag once;

    std::call_once(once, [&]() {
        if (listeningSocket <= 0) {
            throw StandardException("Invalid socket", __FILE__, __LINE__);
        }
        instance = new TThreadApplicationServer(listeningSocket, parent);
    });
    return instance;
}

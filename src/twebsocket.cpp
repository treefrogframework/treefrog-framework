/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "twebsocket.h"
#include "tatomicptr.h"
#include "tdispatcher.h"
#include "turlroute.h"
#include "twebsocketworker.h"
#include <TWebApplication>
#include <QMap>
#include <QMutex>

constexpr int64_t WRITE_LENGTH = 1280;
constexpr int BUFFER_RESERVE_SIZE = 127;

namespace {
QMap<qintptr, TWebSocket*> socketManager;
QRecursiveMutex mutex;
}


TWebSocket::TWebSocket(int socketDescriptor, const QHostAddress &address, const THttpRequestHeader &header, QObject *parent) :
    QTcpSocket(parent),
    TAbstractWebSocket(header)
{
    setSocketDescriptor(socketDescriptor);
    setPeerAddress(address);

    _recvBuffer.reserve(BUFFER_RESERVE_SIZE);
    QMutexLocker locker(&mutex);
    socketManager.insert(socketDescriptor, this);

    connect(this, SIGNAL(readyRead()), this, SLOT(readRequest()));
    connect(this, SIGNAL(sendByWorker(const QByteArray &)), this, SLOT(sendRawData(const QByteArray &)));
    connect(this, SIGNAL(disconnectByWorker()), this, SLOT(close()));
}


TWebSocket::~TWebSocket()
{
    tSystemDebug("~TWebSocket");
    QMutexLocker locker(&mutex);
    socketManager.remove(socketDescriptor());
}


void TWebSocket::close()
{
    QTcpSocket::close();
}


void TWebSocket::sendTextForPublish(const QString &text, const QObject *except)
{
    tSystemDebug("sendText  text len:{}  (pid:{})", (qint64)text.length(), (int)QCoreApplication::applicationPid());
    if (except != this) {
        TAbstractWebSocket::sendText(text);
    }
}


void TWebSocket::sendBinaryForPublish(const QByteArray &binary, const QObject *except)
{
    tSystemDebug("sendBinary  binary len:{}  (pid:{})", (qint64)binary.length(), (int)QCoreApplication::applicationPid());
    if (except != this) {
        TAbstractWebSocket::sendBinary(binary);
    }
}


void TWebSocket::sendPong(const QByteArray &data)
{
    tSystemDebug("sendPong  data len:{}  (pid:{})", (qint64)data.length(), (int)QCoreApplication::applicationPid());
    TAbstractWebSocket::sendPong(data);
}


bool TWebSocket::canReadRequest() const
{
    for (const auto &frm : _frames) {
        if (frm.isFinalFrame() && frm.state() == TWebSocketFrame::ProcessingState::Completed) {
            return true;
        }
    }
    return false;
}


void TWebSocket::readRequest()
{
    if (_myWorkerCounter > 0) {
        tSystemWarn("Worker already running  (sd:{})", socketDescriptor());
        return;
    }

    int bytes = bytesAvailable();
    if (bytes > 0) {
        int sz = _recvBuffer.size();
        _recvBuffer.resize(sz + bytes);
        int rd = QTcpSocket::read(_recvBuffer.data() + sz, bytes);
        if (rd != bytes) [[unlikely]] {
            tSystemError("socket read error");
            _recvBuffer.resize(0);
            return;
        }
    }

    int len = parse(_recvBuffer);
    if (len < 0) {
        tSystemError("WebSocket parse error [{}:{}]", __FILE__, __LINE__);
        disconnect();
        return;
    }

    QList<QPair<int, QByteArray>> payloads;
    QByteArray pay;

    while (canReadRequest()) {
        int opcode = _frames.first().opCode();
        pay.resize(0);

        while (!_frames.isEmpty()) {
            TWebSocketFrame frm = _frames.takeFirst();
            pay += frm.payload();
            if (frm.isFinalFrame() && frm.state() == TWebSocketFrame::ProcessingState::Completed) {
                payloads << qMakePair(opcode, pay);
                break;
            }
        }
    }

    if (!payloads.isEmpty()) {
        // Starts worker thread
        TWebSocketWorker *worker = new TWebSocketWorker(TWebSocketWorker::RunMode::Receiving, this, _reqHeader.path());
        worker->setPayloads(payloads);
        startWorker(worker);
    }
}


void TWebSocket::startWorkerForOpening(const TSession &session)
{
    TWebSocketWorker *worker = new TWebSocketWorker(TWebSocketWorker::RunMode::Opening, this, _reqHeader.path());
    worker->setSession(session);
    startWorker(worker);
}


void TWebSocket::startWorkerForClosing()
{
    if (!_closing.load()) {
        TWebSocketWorker *worker = new TWebSocketWorker(TWebSocketWorker::RunMode::Closing, this, _reqHeader.path());
        startWorker(worker);
    }
}


void TWebSocket::startWorker(TWebSocketWorker *worker)
{
    worker->moveToThread(Tf::app()->thread());
    connect(worker, SIGNAL(finished()), this, SLOT(releaseWorker()));
    ++_myWorkerCounter;  // count-up
    worker->start();
}


void TWebSocket::releaseWorker()
{
    TWebSocketWorker *worker = dynamic_cast<TWebSocketWorker *>(sender());
    if (worker) {
        worker->deleteLater();
        --_myWorkerCounter;  // count-down

        if (_deleting.load()) {
            deleteLater();
        } else {
            if (bytesAvailable() > 0) {
                readRequest();
            }
        }
    }
}


void TWebSocket::deleteLater()
{
    tSystemDebug("TWebSocket::deleteLater  countWorkers:{}  deleting:{}", (int)_myWorkerCounter, (bool)_deleting);

    if (!_deleting.exchange(true)) {
        startWorkerForClosing();
        return;
    }

    if ((int)_myWorkerCounter == 0) {
        QMutexLocker locker(&mutex);
        socketManager.remove(socketDescriptor());
        QTcpSocket::deleteLater();
    }
}


void TWebSocket::sendRawData(const QByteArray &data)
{
    if (data.isEmpty())
        return;

    int64_t total = 0;
    for (;;) {
        if (_deleting.load()) {
            return;
        }

        if (QTcpSocket::bytesToWrite() > 0) {
            if (!waitForBytesWritten()) [[unlikely]] {
                Tf::warn("websocket error: waitForBytesWritten function [{}]", errorString());
                break;
            }
        }

        int64_t written = QTcpSocket::write(data.data() + total, std::min((int64_t)data.length() - total, WRITE_LENGTH));
        if (written <= 0) [[unlikely]] {
            Tf::warn("websocket write error: total:{} ({})", (int)total, (int)written);
            break;
        }

        total += written;
        if (total >= data.length()) {
            break;
        }
    }
}


int64_t TWebSocket::writeRawData(const QByteArray &data)
{
    // Calls send-function in main thread
    emit sendByWorker(data);
    return data.length();
}


void TWebSocket::disconnect()
{
    // Calls close-function in main thread
    emit disconnectByWorker();
    stopKeepAlive();
}


TAbstractWebSocket *TWebSocket::searchSocket(qintptr socket)
{
    QMutexLocker locker(&mutex);
    return socketManager.value(socket, nullptr);
}


void TWebSocket::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == _keepAliveTimer->timerId()) {
        sendPing();
    } else {
        QTcpSocket::timerEvent(event);
    }
}

/* Copyright (c) 2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "thttpclient.h"
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QThread>

/*!
  \class THttpClient
  \brief The THttpClient class sends HTTP requests to another server
  and receives the replies.

  The functions block until the reply is received or the timeout occurs.

  \code
  THttpClient client;
  QNetworkReply *reply = client.get(QUrl("https://example.com/api/items"));
  if (reply->isFinished() && reply->error() == QNetworkReply::NoError) {
      QJsonDocument json = QJsonDocument::fromJson(reply->readAll());
  }
  \endcode

  The timeout is the time in milliseconds without receiving data. When it occurs,
  reply->isFinished() returns false and the received data is discarded.

  The returned reply belongs to this client. Read it while the client exists,
  and don't return it from the function in which the client was created.

  HTTP headers are set by QNetworkRequest:

  \code
  QNetworkRequest request(QUrl("https://example.com/api/items"));
  request.setRawHeader("Authorization", "Bearer " + token);
  request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  QNetworkReply *reply = client.post(request, data);
  \endcode
  \sa https://doc.qt.io/qt-6/qnetworkreply.html
*/

namespace {
bool waitForReadyRead(QNetworkReply *reply, int msecs)
{
    QEventLoop eventLoop;
    QElapsedTimer idleTimer;
    int bytes = 0;

    idleTimer.start();
    do {
        if (bytes != reply->bytesAvailable()) {
            idleTimer.restart();
            bytes = reply->bytesAvailable();
        }

        eventLoop.processEvents();
    } while (!reply->isFinished() && idleTimer.elapsed() < msecs);

    return reply->isFinished();
}
}


/*!
  Constructor.
*/
THttpClient::THttpClient() :
    _manager(new QNetworkAccessManager(QThread::currentThread()->parent()))
{
}


/*!
  Destructor. The replies returned by this client are deleted, too.
*/
THttpClient::~THttpClient()
{
    _manager->deleteLater();
}

/*!
  Sends a GET request to the \a url and returns the reply. The timeout is
  \a msecs milliseconds.
*/
QNetworkReply *THttpClient::get(const QUrl &url, int msecs)
{
    return get(QNetworkRequest(url), msecs);
}

/*!
  Sends a GET request of the \a request and returns the reply. The timeout is
  \a msecs milliseconds.
*/
QNetworkReply *THttpClient::get(const QNetworkRequest &request, int msecs)
{
    QNetworkReply *reply = _manager->get(request);

    if (!waitForReadyRead(reply, msecs)) {
        reply->readAll();  // clear data
    }
    return reply;
}

/*!
  Sends a POST request with the body of the \a json to the \a url and returns the
  reply. The timeout is \a msecs milliseconds.
*/
QNetworkReply *THttpClient::post(const QUrl &url, const QJsonDocument &json, int msecs)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    return post(request, json.toJson(QJsonDocument::Compact), msecs);
}

/*!
  Sends a POST request of the \a request with the body of the \a data and returns
  the reply. The Content-Type header should be set to the request. The timeout is
  \a msecs milliseconds.
*/
QNetworkReply *THttpClient::post(const QNetworkRequest &request, const QByteArray &data, int msecs)
{
    QNetworkReply *reply = _manager->post(request, data);

    if (!waitForReadyRead(reply, msecs)) {
        reply->readAll();  // clear data
    }
    return reply;
}

/*!
  Sends a PUT request with the body of the \a json to the \a url and returns the
  reply. The timeout is \a msecs milliseconds.
*/
QNetworkReply *THttpClient::put(const QUrl &url, const QJsonDocument &json, int msecs)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    return put(request, json.toJson(QJsonDocument::Compact), msecs);
}

/*!
  Sends a PUT request of the \a request with the body of the \a data and returns
  the reply. The Content-Type header should be set to the request. The timeout is
  \a msecs milliseconds.
*/
QNetworkReply *THttpClient::put(const QNetworkRequest &request, const QByteArray &data, int msecs)
{
    QNetworkReply *reply = _manager->put(request, data);

    if (!waitForReadyRead(reply, msecs)) {
        reply->readAll();  // clear data
    }
    return reply;
}

/*!
  Sends a DELETE request to the \a url and returns the reply. The timeout is
  \a msecs milliseconds.
*/
QNetworkReply *THttpClient::deleteResource(const QUrl &url, int msecs)
{
    return deleteResource(QNetworkRequest(url), msecs);
}

/*!
  Sends a DELETE request of the \a request and returns the reply. The timeout is
  \a msecs milliseconds.
*/
QNetworkReply *THttpClient::deleteResource(const QNetworkRequest &request, int msecs)
{
    QNetworkReply *reply = _manager->deleteResource(request);

    if (!waitForReadyRead(reply, msecs)) {
        reply->readAll();  // clear data
    }
    return reply;
}

/*!
  \fn QNetworkAccessManager *THttpClient::manager()
  Returns the network access manager used by this client, for settings such as
  a proxy.
*/

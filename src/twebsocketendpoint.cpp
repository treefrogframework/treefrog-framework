/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "twebsocketframe.h"
#include <TActionController>
#include <TWebSocketEndpoint>


/*!
  \class TWebSocketEndpoint
  \brief The TWebSocketEndpoint is the base class of endpoints for
  WebSocket communication.

  An endpoint is created by the command "tspawn websocket <name>". The name in
  the URL is the class name without "Endpoint", so browsers connect to the
  ChatEndpoint class at ws://host/chat. The following example delivers the
  received messages to all the clients.

  \code
  bool ChatEndpoint::onOpen(const TSession &httpSession)
  {
      if (!isUserLoggedIn(httpSession)) {
          return false;  // Refuses the connection
      }
      session().insert("user", identityKeyOfLoginUser(httpSession));
      subscribe("chatroom");
      return true;
  }

  void ChatEndpoint::onTextReceived(const QString &text)
  {
      publish("chatroom", session().value("user").toString() + ": " + text);
  }

  // Don't remove below this line
  T_DEFINE_CONTROLLER(ChatEndpoint)
  \endcode

  An instance is created for each event, i.e.\ for each call of a handler, so
  values can't be kept in member variables. Use session() to keep values during
  the connection.

  Functions such as sendText(), publish(), subscribe() and close() only register
  the request, which is executed in order after the handler returned. If an
  exception is thrown in the handler, they aren't executed.

  The databases are available in the handlers as in the actions of controllers.
  Transactions are disabled by default.
  \sa TWebSocketSession, transactionEnabled()
*/

/*!
  Constructor.
*/
TWebSocketEndpoint::TWebSocketEndpoint() :
    _taskList(), _rollback(false)
{
}

/*!
  This handler is called when a client requests to open a WebSocket connection.
  If it returns false, the connection is refused and closed. The \a session is
  the HTTP session of the client; it is read-only and changes to it aren't
  saved. This function returns true.
  \sa TWebSocketSession::unite()
*/
bool TWebSocketEndpoint::onOpen(const TSession &session)
{
    Q_UNUSED(session);
    return true;
}

/*!
  This handler is called when the WebSocket connection is closed, either by a
  Close frame from the client or by a disconnection. The \a closeCode is the
  code sent by the client, or Tf::GoingAway if there is none. The client may no
  longer receive messages, but publish() is available to notify other clients.
  The subscriptions are canceled automatically.
  \sa Tf::CloseCode
*/
void TWebSocketEndpoint::onClose(int closeCode)
{
    Q_UNUSED(closeCode);
}

/*!
  This handler is called when the text message \a text is received from
  the client.
*/
void TWebSocketEndpoint::onTextReceived(const QString &text)
{
    Q_UNUSED(text);
}

/*!
  This handler is called when the binary message \a binary is received from
  the client.
*/
void TWebSocketEndpoint::onBinaryReceived(const QByteArray &binary)
{
    Q_UNUSED(binary);
}

/*!
  This handler is called when a Ping frame is received from the client.
  This function replies with a Pong frame of the same \a payload, so call it when
  overriding.
*/
void TWebSocketEndpoint::onPing(const QByteArray &payload)
{
    sendPong(payload);
}

/*!
  This handler is called when a Pong frame is received from the client.
*/
void TWebSocketEndpoint::onPong(const QByteArray &payload)
{
    Q_UNUSED(payload);
}

/*!
  Returns the endpoint name, i.e.\ the class name without "Endpoint".
  \sa className()
*/
QString TWebSocketEndpoint::name() const
{
    return className().remove(QRegularExpression("Endpoint$"));
}

/*!
  Sends the given \a text to the client as a text message.
  \sa publish()
*/
void TWebSocketEndpoint::sendText(const QString &text)
{
    _taskList << qMakePair((int)SendText, QVariant(text));
}

/*!
  Sends the given \a binary to the client as a binary message.
*/
void TWebSocketEndpoint::sendBinary(const QByteArray &binary)
{
    _taskList << qMakePair((int)SendBinary, QVariant(binary));
}

/*!
  Sends a Ping frame with the \a payload to the client to check that the
  connection is still alive.
  \sa startKeepAlive(), onPong()
*/
void TWebSocketEndpoint::sendPing(const QByteArray &payload)
{
    ping(payload);
}

/*!
  Sends a Ping frame. This is the same as sendPing().
*/
void TWebSocketEndpoint::ping(const QByteArray &payload)
{
    _taskList << qMakePair((int)SendPing, QVariant(payload));
}

/*!
  Sends a pong message. Internal use.
*/
void TWebSocketEndpoint::sendPong(const QByteArray &payload)
{
    _taskList << qMakePair((int)SendPong, QVariant(payload));
}

/*!
  Closes the WebSocket connection with the client by sending a Close frame of
  the \a closeCode.
  \sa Tf::CloseCode
*/
void TWebSocketEndpoint::close(int closeCode)
{
    _taskList << qMakePair((int)SendClose, QVariant(closeCode));
}

/*!
  Sends the given \a text to the socket of the ID \a sid as a text message. Only
  the sockets in the same application server process can be specified. To send
  messages to other clients, use publish().
*/
void TWebSocketEndpoint::sendText(int sid, const QString &text)
{
    QVariantList info;
    info << sid << text;
    _taskList << qMakePair((int)SendTextTo, QVariant(info));
}

/*!
  Sends the given \a binary to the socket of the ID \a sid as a binary message.
  Only the sockets in the same application server process can be specified. To
  send messages to other clients, use publish().
*/
void TWebSocketEndpoint::sendBinary(int sid, const QByteArray &binary)
{
    QVariantList info;
    info << sid << binary;
    _taskList << qMakePair((int)SendBinaryTo, QVariant(info));
}

/*!
  Closes the WebSocket connection of the socket ID \a sid by sending a Close
  frame of the \a closeCode. Only the sockets in the same application server
  process can be specified.
*/
void TWebSocketEndpoint::closeSocket(int sid, int closeCode)
{
    QVariantList info;
    info << sid << closeCode;
    _taskList << qMakePair((int)SendCloseTo, QVariant(info));
}

/*!
  Returns true if a user is logged in on the HTTP session \a session; otherwise
  returns false.
  \sa TActionController::userLogin()
*/
bool TWebSocketEndpoint::isUserLoggedIn(const TSession &session)
{
    return session.contains(TActionController::loginUserNameKey());
}

/*!
  Returns the identity key of the user logged in on the HTTP session \a session,
  which is the value of TAbstractUser::identityKey(). If no user is logged in,
  returns an empty string.
*/
QString TWebSocketEndpoint::identityKeyOfLoginUser(const TSession &session)
{
    return session.value(TActionController::loginUserNameKey()).toString();
}


/*!
  Returns the names of the endpoints to which clients can't connect. Internal use
  only.
*/
const QStringList &TWebSocketEndpoint::disabledEndpoints()
{
    static const QStringList disabledNames = {"application"};
    return disabledNames;
}

/*!
  Subscribes to the \a topic. The messages published to the topic are sent to the
  client until it unsubscribes or the connection is closed. If \a local is false,
  the messages published by this socket itself aren't sent to it.
  \sa publish(const QString &topic, const QString &text), unsubscribe()
*/
void TWebSocketEndpoint::subscribe(const QString &topic, bool local)
{
    QVariantList subinfo;
    subinfo << topic << local;
    _taskList << qMakePair((int)Subscribe, QVariant(subinfo));
}

/*!
  Unsubscribes from the \a topic.
  \sa subscribe(const QString &topic, bool local)
*/
void TWebSocketEndpoint::unsubscribe(const QString &topic)
{
    _taskList << qMakePair((int)Unsubscribe, QVariant(topic));
}

/*!
  Unsubscribes from all the topics.
  \sa unsubscribe(const QString &topic)
*/
void TWebSocketEndpoint::unsubscribeFromAll()
{
    _taskList << qMakePair((int)UnsubscribeFromAll, QVariant());
}

/*!
  Sends the \a text message to all the clients that subscribe to the \a topic,
  including those connected to other application server processes of the host.
  \sa subscribe(const QString &topic, bool local), TActionController::publish(), TJobScheduler::publish()
*/
void TWebSocketEndpoint::publish(const QString &topic, const QString &text)
{
    QVariantList message;
    message << topic << text;
    _taskList << qMakePair((int)PublishText, QVariant(message));
}

/*!
  Sends the \a binary message to all the clients that subscribe to the \a topic,
  including those connected to other application server processes of the host.
  \sa subscribe(const QString &topic, bool local)
*/
void TWebSocketEndpoint::publish(const QString &topic, const QByteArray &binary)
{
    QVariantList message;
    message << topic << binary;
    _taskList << qMakePair((int)PublishBinary, QVariant(message));
}

/*!
  Starts sending Ping frames to the client: when there is no communication for
  \a interval seconds, a Ping frame is sent to check that the link is
  operating. If \a interval is 0 or less, stops it.
  \sa keepAliveInterval()
*/
void TWebSocketEndpoint::startKeepAlive(int interval)
{
    if (interval > 0) {
        _taskList << qMakePair((int)StartKeepAlive, QVariant(interval));
    } else {
        _taskList << qMakePair((int)StopKeepAlive, QVariant(0));
    }
}


/*!
  Clears the session, the registered requests and the peer information. Internal
  use only.
*/
void TWebSocketEndpoint::reset()
{
    _sessionStore.reset();
    _taskList.clear();
    _rollback = false;
    _peerAddr.clear();
    _peerPortNumber = 0;
}

/*!
  \fn const TWebSocketSession &TWebSocketEndpoint::session() const
  This is an overloaded function.
*/

/*!
  \fn TWebSocketSession &TWebSocketEndpoint::session()
  Returns the session of the WebSocket connection, which keeps values while the
  connection is open. It is different from the HTTP session, and is stored in the
  memory of the process.
  \sa TWebSocketSession
*/


/*!
  \fn QString TWebSocketEndpoint::className() const
  Returns the class name.
*/

/*!
  \fn void TWebSocketEndpoint::rollbackTransaction()
  Requests to roll back the transactions on the databases after the handler
  returned, instead of committing them. It is effective only when
  transactionEnabled() returns true.
*/

/*!
  \fn bool TWebSocketEndpoint::transactionEnabled() const
  Returns true if transactions are used for the SQL databases in the handlers;
  otherwise returns false. This function returns false. Override it to return
  true to enable transactions; the transaction is then committed after the
  handler returned, or rolled back if an exception is thrown or
  rollbackTransaction() is called.
*/

/*!
  \fn int TWebSocketEndpoint::keepAliveInterval() const
  Returns the interval in seconds of the Ping frames started when the connection
  is opened. This function returns 0, which means that no Ping frame is sent.
  Override it to enable the keep-alive.
  \sa startKeepAlive()
*/

/*!
  \fn QHostAddress TWebSocketEndpoint::peerAddress() const
  Returns the address of the connected client. When a reverse proxy is used, it
  is the address of the proxy.
*/

/*!
  \fn uint16_t TWebSocketEndpoint::peerPort() const
  Returns the port of the connected client.
*/

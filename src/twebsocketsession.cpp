/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TSession>
#include <TWebSocketSession>

/*!
  \class TWebSocketSession
  \brief The TWebSocketSession class holds values associated with one WebSocket
  connection.

  It is accessed by TWebSocketEndpoint::session() and exists until the connection
  is closed. This class inherits QVariantMap class.

  \code
  session().insert("room", "lobby");
  QString room = session().value("room").toString();
  \endcode
  \sa TWebSocketEndpoint::session(), https://doc.qt.io/qt-6/qvariant.html#QVariantMap-typedef
*/


/*!
  Inserts all the items of the HTTP session \a session into this session. If a
  key is common to both sessions, its value will be replaced with the value
  stored in \a session.
*/
TWebSocketSession &TWebSocketSession::unite(const TSession &session)
{
    QVariantMap::insert(session);
    return *this;
}


/*!
  \fn TWebSocketSession::TWebSocketSession()
  Constructor.
*/

/*!
  \fn TWebSocketSession::TWebSocketSession(const TWebSocketSession &);
  Copy constructor.
*/

/*!
  \fn TWebSocketSession &TWebSocketSession::operator=(const TWebSocketSession &)
  Assignment operator.
*/

/*!
  \fn TWebSocketSession::iterator TWebSocketSession::insert(const QString &key, const QVariant &value)
  Inserts a new item with the \a key and a value of \a value.
  If there is already an item with the \a key, that item's value is
  replaced with \a value.
*/

/*!
  \fn const QVariant TWebSocketSession::value(const QString &key) const
  Returns the value associated with the \a key. If there is no item with the
  \a key, returns an invalid QVariant.
*/

/*!
  \fn const QVariant TWebSocketSession::value(const QString &key, const QVariant &defaultValue) const;
  This is an overloaded function.
  If the session contains no item with the given \a key, the function
  returns \a defaultValue.
*/


/*!
  \fn void TWebSocketSession::reset()
  Removes all the items.
*/

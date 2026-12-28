/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include <TActionController>
#include <TAppSettings>
#include <TSession>

/*!
  \class TSession
  \brief The TSession class holds the information associated with an individual
  visitor over requests.

  This class inherits QVariantMap, i.e. a map of keys and values. In an action,
  get the object by TActionController::session(). The values are stored in the
  session store after the action has been executed, therefore they must be of a
  type that can be serialized by QDataStream.

  \code
  session().insert("cart", 10);
  int cart = session().value("cart", 0).toInt();
  session().remove("cart");
  \endcode

  The store is specified by the option Session.StoreType in application.ini.
  \sa TActionController::session(), TActionController::setSession(), TSessionStore
*/


/*!
  Removes all values from the session and generates a new token for CSRF
  protection.
*/
void TSession::reset()
{
    QVariantMap::clear();
    // Agsinst CSRF
    TActionController::setCsrfProtectionInto(*this);
}


/*!
  Disabled. Use reset() instead.
*/
void TSession::clear()
{
    tSystemWarn("TSession::clear()  disabled");
}

/*!
  Returns the session name, i.e. the name of the cookie, which is specified by the
  option Session.Name in application.ini.
*/
QByteArray TSession::sessionName()
{
    return Tf::appSettings()->value(Tf::SessionName).toByteArray();
}


/*!
  \fn TSession::TSession(const QByteArray &id = QByteArray())
  Constructs an empty session with the ID \a id.
*/

/*!
  \fn TSession::TSession(const TSession &other)
  Copy constructor.
*/

/*!
  \fn QByteArray TSession::id() const
  Returns the session ID.
*/

/*!
  \fn TSession::iterator TSession::insert(const QString &key, const QVariant &value)
  Inserts a new item with the \a key and the \a value. If there is already an
  item with the \a key, its value is replaced.
*/

/*!
  \fn const QVariant TSession::value(const QString &key) const
  Returns the value associated with the \a key. If there is no such item, an
  invalid QVariant is returned.
*/

/*!
  \fn const QVariant TSession::value(const QString &key, const QVariant &defaultValue) const
  This is an overloaded function. If the session contains no item with the
  \a key, \a defaultValue is returned.
*/

/*!
  \fn int TSession::remove(const QString &key)
  Removes the item with the \a key. Returns the number of removed items, 0 or 1.
*/

/*!
  \fn QVariant TSession::take(const QString &key)
  Removes the item with the \a key and returns its value. If there is no such
  item, an invalid QVariant is returned.
*/

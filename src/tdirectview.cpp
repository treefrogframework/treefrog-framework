/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include <TDirectView>
#include <TActionController>
#include <TSession>

/*!
  \class TDirectView
  \brief The TDirectView class is the base class of views that are accessed
  directly by a URL, without a controller of the application.

  It adds the access to the session and the cookies to the functions of
  TActionView.
  \sa TActionView
*/


/*!
  Returns the current HTTP session.
*/
const TSession &TDirectView::session() const
{
    return controller()->session();
}


/*!
  Returns the current HTTP session. This allows setting values.
*/
TSession &TDirectView::session()
{
    return _actionController->session();
}


/*!
  Adds the \a cookie to the response.
  \sa TActionController::addCookie()
*/
bool TDirectView::addCookie(const TCookie &cookie)
{
    return _actionController->addCookie(cookie);
}


/*!
  This is an overloaded function. Creates a cookie from the arguments and adds
  it to the response.
*/
bool TDirectView::addCookie(const QByteArray &name, const QByteArray &value, const QDateTime &expire, const QString &path, const QString &domain, bool secure, bool httpOnly)
{
    return _actionController->addCookie(name, value, expire, path, domain, secure, httpOnly);
}

/*!
  \fn TDirectView::TDirectView()
  Constructor.
*/

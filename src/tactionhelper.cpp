/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "turlroute.h"
#include <TActionController>
#include <TActionHelper>
#include <THttpUtility>
#include <TSystemGlobal>

/*!
  \class TActionHelper
  \brief The TActionHelper class provides functions to create URLs of actions.

  TActionController and TActionView inherit this class, so that the functions
  can be called in both of actions and templates.

  \li url() : URL of any action
  \li urla() : URL of an action of the current controller
  \li urlq() : URL of the current action with another query string

  \code
  url("Blog", "show", 10);                      // "/Blog/show/10"
  urla("show", 10);                             // "/Blog/show/10" in BlogController
  urla("index", QVariantMap {{"page", 2}});     // "/Blog/index?page=2"
  urlq(QVariantMap {{"page", 2}});              // Current URL with "?page=2"
  \endcode

  If a route to the action is defined in config/routes.cfg, its URL is returned.
*/


/*!
  Returns the URL of the \a action of the \a controller with the arguments
  \a args. If \a controller is empty, the current controller is used. If
  \a action is empty, the active action is used. If all of \a controller,
  \a action and \a args are empty, the current arguments are also used.
  Each item of \a args is encoded, so that it can contain any characters, such as
  '/'; don't encode it in advance. To output the URL, use toEncoded().
  The items of \a query are set as the query string; their values are encoded.
  \sa urla(), urlq()
*/
QUrl TActionHelper::url(const QString &controller, const QString &action,
    const QStringList &args, const QVariantMap &query) const
{
    QString querystr;
    for (auto it = query.begin(); it != query.end(); ++it) {
        if (!it.key().isEmpty()) {
            querystr += it.key();
            querystr += QLatin1Char('=');
            querystr += THttpUtility::toUrlEncoding(it.value().toString());
            querystr += QLatin1Char('&');
        }
    }
    querystr.chop(1);

    return url(controller, action, args, querystr);
}

/*!
  This is an overloaded function. The string \a query is set as the query
  string as it is, therefore it must have been encoded.
*/
QUrl TActionHelper::url(const QString &controller, const QString &action,
    const QStringList &arguments, const QString &query) const
{
    Q_ASSERT(this->controller());
    const QString ctrl = (controller.isEmpty()) ? this->controller()->name() : controller;
    const QString act = (action.isEmpty()) ? this->controller()->activeAction() : action;
    QStringList args = (controller.isEmpty() && action.isEmpty() && arguments.isEmpty()) ? this->controller()->arguments() : arguments;
    for (auto &a : args) {
        a = QString::fromLatin1(QUrl::toPercentEncoding(a));  // including '/' and '?'
    }
    QString path = TUrlRoute::instance().findUrl(ctrl, act, args);

    if (path.isEmpty()) {
        path.append('/').append(ctrl).append('/').append(act);

        for (auto &a : args) {
            path.append('/').append(a);
        }
    }

    // appends query items
    if (!query.isEmpty()) {
        if (!query.startsWith('?')) {
            path += QLatin1Char('?');
        }
        path += query;
    }

    return QUrl(path);
}

/*!
  This is an overloaded function. If \a arg can be converted to a string list,
  all strings of it are set as the arguments.
*/
QUrl TActionHelper::url(const QString &controller, const QString &action, const QVariant &arg) const
{
    if (arg.canConvert<QStringList>()) {
        return url(controller, action, arg.toStringList());
    } else {
        return url(controller, action, arg.toString());
    }
}

/*!
  This is an overloaded function. If \a arg can be converted to a string list,
  all strings of it are set as the arguments.
*/
QUrl TActionHelper::urla(const QString &action, const QVariant &arg) const
{
    if (arg.canConvert<QStringList>()) {
        return urla(action, arg.toStringList());
    } else {
        return urla(action, arg.toString());
    }
}

/*!
  \fn QUrl TActionHelper::url(const QString &controller, const QString &action, int arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::url(const QString &controller, const QString &action, uint arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::url(const QString &controller, const QString &action, int64_t arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::url(const QString &controller, const QString &action, uint64_t arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::url(const QString &controller, const QString &action, const QString &arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::url(const QString &controller, const QString &action, const QVariantMap &query) const
  This is an overloaded function. Returns the URL without arguments but with
  the query string \a query.
*/

/*!
  \fn QUrl TActionHelper::urla(const QString &action, const QStringList &args, const QVariantMap &query) const
  Returns the URL of the \a action of the current controller with the arguments
  \a args. If \a action is empty, the active action is used. The items of
  \a query are set as the query string; their values are encoded.
  \sa url()
*/

/*!
  \fn QUrl TActionHelper::urla(const QString &action, const QStringList &args, const QString &query) const
  This is an overloaded function. The string \a query is set as the query
  string as it is, therefore it must have been encoded.
*/

/*!
  \fn QUrl TActionHelper::urla(const QString &action, const QString &arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::urla(const QString &action, int arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::urla(const QString &action, uint arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::urla(const QString &action, int64_t arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::urla(const QString &action, uint64_t arg) const
  This is an overloaded function. Returns the URL with one argument \a arg.
*/

/*!
  \fn QUrl TActionHelper::urla(const QString &action, const QVariantMap &query) const
  This is an overloaded function. Returns the URL without arguments but with
  the query string \a query.
*/

/*!
  \fn QUrl TActionHelper::urlq(const QVariantMap &query) const
  Returns the URL of the active action with the current arguments and the query
  string \a query. The current query string isn't inherited. Equivalent to
  url(QString(), QString(), QStringList(), query).
*/

/*!
  \fn QUrl TActionHelper::urlq(const QString &query) const
  This is an overloaded function. The string \a query is set as the query
  string as it is, therefore it must have been encoded.
*/

/*!
  \fn const TAbstractController *TActionHelper::controller() const
  Must be implemented by subclasses to return the current controller.
*/

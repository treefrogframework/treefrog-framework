/* Copyright (c) 2011-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include <TAbstractController>
#include <TFormValidator>

/*!
  \class TAbstractController
  \brief The TAbstractController class is the abstract base class
  of controllers, providing functionality common to controllers.
  \sa TActionController, TActionMailer
*/

/*!
  Constructor.
*/
TAbstractController::TAbstractController() :
    QObject()
{
}

/*!
  Exports the \a value as a variable of the \a name for views. If \a overwrite
  is false, the variable exported already isn't replaced. An invalid \a value is
  ignored. Usually, use the macro texport() instead.
  \sa texport(), TActionView::variant()
*/
void TAbstractController::exportVariant(const QString &name, const QVariant &value, bool overwrite)
{
    if (!value.isValid()) {
        tSystemWarn("An invalid QVariant object for exportVariant(), name:{}", name);
        return;
    }

    if (overwrite || !_exportVars.contains(name)) {
        _exportVars.insert(name, value);
    }
}

/*!
  Exports the variables of the \a map. The ones exported already take
  precedence. Internal use only.
*/
void TAbstractController::exportVariants(const QVariantMap &map)
{
    if (_exportVars.isEmpty()) {
        _exportVars = map;
    } else {
        auto tmp = _exportVars;
        _exportVars = map;
        _exportVars.insert(tmp);
    }
}

/*!
  Exports the messages of the validation errors of \a v for views. The name of
  each variable is composed of the \a prefix and the key of the error.

  \code
  if (!validator.validate(request().formItems("blog"))) {
      exportValidationErrors(validator);  // e.g. 'err_title' for the key 'title'
      render("create");
  }
  \endcode
  \sa TFormValidator
*/
void TAbstractController::exportValidationErrors(const TFormValidator &v, const QString &prefix)
{
    for (auto &key : (const QStringList &)v.validationErrorKeys()) {
        QString msg = v.errorMessage(key);
        exportVariant(prefix + key, QVariant(msg));
    }
}

/*!
  Returns a class name of a view for the action \a action of the
  active controller. Internal use only.
*/
QString TAbstractController::viewClassName(const QString &action) const
{
    return viewClassName("", action);
}

/*!
  Returns the class name of the view for the \a action of the \a contoller. The
  active action or this controller is used if the parameter is empty.
  Internal use only.
*/
QString TAbstractController::viewClassName(const QString &contoller, const QString &action) const
{
    // If action string is empty, active action name.
    // If controller string is empty, active contoller name.
    return (contoller.isEmpty() ? name().toLower() : contoller.toLower()) + '_' + (action.isEmpty() ? activeAction() : action) + QLatin1String("View");
}


/*!
  Sets a flash variable. This implementation throws a StandardException.
  \sa TActionController::setFlash()
*/
void TAbstractController::setFlash(const QString &, const QVariant &)
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Returns the string rendered with a template. This implementation throws
  a StandardException.
  \sa TActionController::getRenderingData()
*/
QString TAbstractController::getRenderingData(const QString &, const QVariantMap &)
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Returns the HTTP request. This implementation throws a StandardException.
  \sa TActionController::httpRequest()
*/
const THttpRequest &TAbstractController::httpRequest() const
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Returns the HTTP request. This implementation throws a StandardException.
  \sa TActionController::request()
*/
const THttpRequest &TAbstractController::request() const
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Returns the HTTP session. This implementation throws a StandardException.
  \sa TActionController::session()
*/
const TSession &TAbstractController::session() const
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Returns the HTTP session. This implementation throws a StandardException.
  \sa TActionController::session()
*/
TSession &TAbstractController::session()
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Adds a cookie. This implementation throws a StandardException.
  \sa TActionController::addCookie()
*/
bool TAbstractController::addCookie(const TCookie &)
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Adds a cookie. This implementation throws a StandardException.
  \sa TActionController::addCookie()
*/
bool TAbstractController::addCookie(const QByteArray &, const QByteArray &, const QDateTime &, const QString &, const QString &, bool, bool, const QByteArray &)
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Adds a cookie. This implementation throws a StandardException.
  \sa TActionController::addCookie()
*/
bool TAbstractController::addCookie(const QByteArray &, const QByteArray &, int64_t , const QString &, const QString &, bool, bool, const QByteArray &)
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}


/*!
  Returns true if a user is logged in. This implementation throws
  a StandardException.
  \sa TActionController::isUserLoggedIn()
*/
bool TAbstractController::isUserLoggedIn() const
{
    throw StandardException("Not implemented error", __FILE__, __LINE__);
}

/*!
  \fn const QVariantMap &TAbstractController::allVariants() const

  Returns all the exported variables. Internal use only.
*/

/*!
  \fn virtual QString TAbstractController::name() const

  This function is reimplemented in subclasses to return a
  controller name.
*/

/*!
  \fn virtual QString TAbstractController::activeAction() const
  This function is reimplemented in subclasses to return the name of the active
  action.
*/

/*!
  \fn QVariant TAbstractController::variant(const QString &name) const
  Returns the value of the exported variable of the \a name, or an invalid
  QVariant if it isn't exported.
*/

/*!
  \fn bool TAbstractController::hasVariant(const QString &name) const
  Returns true if a variable of the \a name is exported for views; otherwise
  returns false.
*/

/*!
  \fn virtual QStringList TAbstractController::arguments() const
  Returns the arguments of the active action. This implementation returns an
  empty list.
*/

/*!
  \fn virtual QByteArray TAbstractController::authenticityToken() const
  Returns the authenticity token. This implementation returns an empty array.
  \sa TActionController::authenticityToken()
*/

/*!
  \fn virtual QVariantMap TAbstractController::flashVariants() const
  Returns the flash variables. This implementation returns an empty map.
  \sa TActionController::flashVariants()
*/

/*!
  \fn virtual QVariant TAbstractController::flashVariant(const QString &) const
  Returns a flash variable. This implementation returns an invalid QVariant.
  \sa TActionController::flashVariant()
*/

/*!
  \fn virtual QJsonObject TAbstractController::flashVariantsJson() const
  Returns the flash variables as a JSON object. This implementation returns an
  empty object.
  \sa TActionController::flashVariantsJson()
*/

/*!
  \fn virtual QJsonObject TAbstractController::flashVariantJson(const QString &) const
  Returns a flash variable as a JSON object. This implementation returns an
  empty object.
  \sa TActionController::flashVariantJson()
*/

/*!
  \fn TActionContext *TAbstractController::context()
  Returns the context in which the controller is running.
  Internal use only.
*/

/*!
  \fn void TAbstractController::setContext(TActionContext *context)
  Sets the \a context in which the controller is running. Internal use only.
*/

/*!
  \fn static QThread *TAbstractController::currentThread()
  Returns the current thread.
*/

/*!
  \fn virtual void TAbstractController::reset()
  Clears the data of the controller. This implementation does nothing.
  Internal use only.
*/

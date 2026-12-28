/* Copyright (c) 2010-2025, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsystemglobal.h"
#include <QDir>
#include <QMutex>
#include <QMutexLocker>
#include <TActionController>
#include <TActionView>
#include <THtmlAttribute>
#include <THttpUtility>
#include <TReactComponent>
#include <TWebApplication>

/*!
  \class TActionView
  \brief The TActionView class is the abstract base class of views.

  View classes are generated from the template files, such as
  views/blog/index.erb, by the command tmake; it isn't necessary to write a
  subclass by hand. The functions of this class, TViewHelper and TActionHelper
  can be called in the templates.

  \code
  <%#include "blog.h" %>
  <% tfetch(QList<Blog>, blogList); %>
  <h1><%= controller()->name() %></h1>
  <% for (const auto &blog : blogList) { %>
    <p><%== linkTo("Show", urla("show", blog.id())) %> <%= blog.title() %></p>
  <% } %>
  \endcode

  The tags of ERB have the following meanings:
  \li <tt>&lt;% ... %&gt;</tt> : executes C++ code.
  \li <tt>&lt;%= ... %&gt;</tt> : outputs the value with HTML escape. Same as eh().
  \li <tt>&lt;%== ... %&gt;</tt> : outputs the value without escape. Same as echo().
  \li <tt>&lt;%=$ name %&gt;</tt> : outputs the exported variable with HTML escape. Same as tehex(name).
  \li <tt>&lt;%==$ name %&gt;</tt> : outputs the exported variable without escape. Same as techoex(name).
  \li <tt>&lt;%# ... %&gt;</tt> : comment.

  Use the escaped output for values given by users, to prevent cross-site
  scripting. The functions of TViewHelper that create HTML tags must be output
  without escape.
  \sa TViewHelper, TActionHelper, tfetch(TYPE,VAR)
*/


/*!
  Constructor.
*/
TActionView::TActionView() :
    QObject(),
    TViewHelper()
{
}

/*!
  Returns the content rendered from the template of the action. This is called in
  a layout template, such as views/layouts/application.erb.

  \code
  <body><%== yield() %></body>
  \endcode
*/
QString TActionView::yield() const
{
    return (_subView) ? _subView->toString() : QString();
}

/*!
  Renders the partial template \a templateName without layout and returns the
  result. If the name doesn't contain a slash, the template in the views/partial
  directory is used; otherwise specify it in the form "directory/template".
  The variables \a vars are passed to the template and can be read by
  tfetch(TYPE,VAR).

  \code
  <%== renderPartial("menu", {{"selected", "blog"}}) %>
  \endcode
*/
QString TActionView::renderPartial(const QString &templateName, const QVariantMap &vars) const
{
    QString temp = templateName;
    if (!temp.contains('/')) {
        temp = QLatin1String("partial/") + temp;
    }
    return (_actionController) ? _actionController->getRenderingData(temp, vars) : QString();
}

/*!
  Renders the React \a component on the server and returns the HTML. The
  component is searched for in the directories public/js/components and
  public/js. This calls ReactDOMServer.renderToString() internally.
  \sa TReactComponent
*/
QString TActionView::renderReact(const QString &component)
{
    QStringList path = {(Tf::app()->publicPath() + "js/components"),
        (Tf::app()->publicPath() + "js")};
    return TReactComponent(component, path).renderToString(component);
}

/*!
  Returns the authenticity token for CSRF protection. A POST request without
  the token is rejected if the CSRF protection is enabled. The function
  formTag() outputs it automatically; use this function for requests sent by
  JavaScript.
  \sa TViewHelper::formTag(), TViewHelper::inputAuthenticityTag()
*/
QString TActionView::authenticityToken() const
{
    return (_actionController) ? QString::fromLatin1(_actionController->authenticityToken().data()) : QString();
}

/*!
  Returns the flash variables set by the controller.
  \sa TActionController::setFlash()
*/
QVariantMap TActionView::flashVariants() const
{
    static QVariantMap dummy;
    return (_actionController) ? _actionController->flashVariants() : dummy;
}

/*!
  \fn QString TActionView::echo(const THtmlAttribute &attr)
  Outputs the HTML attributes \a attr to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(const QVariant &var)
  Outputs the value \a var as a string to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(const QVariantMap &map)
  Outputs the map \a map as a JSON object to the view
  without escape.
*/

/*!
  \fn QString TActionView::eh(const THtmlAttribute &attr)
  Outputs the HTML attributes \a attr to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(const QVariant &var)
  Outputs the value \a var as a string to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(const QVariantMap &map)
  Outputs the map \a map as a JSON object to the view
  with HTML escape.
*/


/*!
  Returns the string to be output for the number \a n in the \a base.
*/
QString TActionView::fromValue(int n, int base)
{
    return QString::number(n, base);
}


/*!
  Returns the string to be output for the number \a n in the \a base.
*/
QString TActionView::fromValue(long n, int base)
{
    return QString::number(n, base);
}


/*!
  Returns the string to be output for the number \a n in the \a base.
*/
QString TActionView::fromValue(ulong n, int base)
{
    return QString::number(n, base);
}


/*!
  Returns the string to be output for the number \a n in the \a base.
*/
QString TActionView::fromValue(qlonglong n, int base)
{
    return QString::number(n, base);
}


/*!
  Returns the string to be output for the number \a n in the \a base.
*/
QString TActionView::fromValue(qulonglong n, int base)
{
    return QString::number(n, base);
}


/*!
  Returns the string to be output for the number \a d. See QString::number() for \a format and
  \a precision.
*/
QString TActionView::fromValue(double d, char format, int precision)
{
    return QString::number(d, format, precision);
}


// Converts to JSON that can be written in a script element. '<' appears only in the strings of
// JSON, so it can be replaced with the escape sequence without changing the value.
static QString toEmbeddableJson(const QJsonDocument &doc)
{
    return QString::fromUtf8(doc.toJson(QJsonDocument::Compact).replace("<", "\\u003c"));
}


/*!
  Returns the string to be output for the JSON object \a object in the compact format.
  The character '<' is output as \c \\u003c, which is the same value in JSON, so that a string
  containing \c \</script\> doesn't end the script element in which the JSON is written.
*/
QString TActionView::fromValue(const QJsonObject &object)
{
    return toEmbeddableJson(QJsonDocument(object));
}


/*!
  Returns the string to be output for the JSON array \a array in the compact format.
  The character '<' is escaped, as in fromValue(const QJsonObject &).
*/
QString TActionView::fromValue(const QJsonArray &array)
{
    return toEmbeddableJson(QJsonDocument(array));
}


/*!
  Returns the string to be output for the JSON document \a doc in the compact format.
  The character '<' is escaped, as in fromValue(const QJsonObject &).
*/
QString TActionView::fromValue(const QJsonDocument &doc)
{
    return toEmbeddableJson(doc);
}


/*!
  Returns the string to be output for the HTML attributes \a attr.
*/
QString TActionView::fromValue(const THtmlAttribute &attr)
{
    return attr.toString().trimmed();
}


/*!
  Returns the string to be output for the value \a var as a string.
*/
QString TActionView::fromValue(const QVariant &var)
{
    if (var.userType() == QMetaType::QUrl) {
        return var.toUrl().toString(QUrl::FullyEncoded);
    } else {
        return var.toString();
    }
}


/*!
  Returns the string to be output for the map \a map as a JSON object.
  The character '<' is escaped, as in fromValue(const QJsonObject &).
*/
QString TActionView::fromValue(const QVariantMap &map)
{
    return toEmbeddableJson(QJsonDocument::fromVariant(map));
}

/*!
  Returns the HTTP request being processed.
*/
const THttpRequest &TActionView::httpRequest() const
{
    return controller()->httpRequest();
}


/*!
  Clears the output, the variables and the controller of this view. Internal use
  only.
*/
void TActionView::reset()
{
    TViewHelper::clear();
    responsebody.resize(0);
    _actionController = nullptr;
    _subView = nullptr;
    _variantMap.clear();
}


/*!
  \fn QString TActionView::echo(const QString &str)
  Outputs the string \a str to the view
  without escape.
  Returns an empty string. Don't output values
  given by users by this function; use eh().
  \sa eh()
*/

/*!
  \fn QString TActionView::echo(const char *str)
  Outputs the string \a str to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(const QByteArray &str)
  Outputs the byte array \a str as a string to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(int n, int base)
  Outputs the number \a n in the \a base to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(double d, char format, int precision)
  Outputs the number \a d to the view without escape. See QString::number() for \a format and
  \a precision.
*/

/*!
  \fn QString TActionView::eh(const QString &str)
  Outputs the string \a str to the view
  with HTML escape.
  Returns an empty string. The tag <tt>&lt;%= ... %&gt;</tt> calls this function.
  \sa echo(), THttpUtility::htmlEscape()
*/

/*!
  \fn QString TActionView::eh(const char *str)
  Outputs the string \a str to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(const QByteArray &str)
  Outputs the byte array \a str as a string to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(int n, int base)
  Outputs the number \a n in the \a base to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(double d, char format, int precision)
  Outputs the number \a d to the view with HTML escape. See QString::number() for \a format and
  \a precision.
*/

/*!
  \fn bool TActionView::hasVariant(const QString &name) const
  Returns true if the variable \a name is exported to the view; otherwise
  returns false.
*/

/*!
  \fn QString TActionView::toString()
  Renders the view and returns the result. This function is implemented in the
  classes generated from the templates.
*/

/*!
  \fn QVariant TActionView::variant(const QString &name) const
  Returns the value of the variable \a name exported to the view, or an invalid
  QVariant if it isn't exported.
  \sa tfetch(TYPE,VAR)
*/

/*!
  \fn const TAbstractController *TActionView::controller() const
  Returns the controller that is rendering this view.
*/

/*!
  \fn const QVariantMap &TActionView::allVariants() const
  Returns all variables exported to the view.
*/

/*!
  \fn QString TActionView::echo(long n, int base)
  Outputs the number \a n in the \a base to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(ulong n, int base)
  Outputs the number \a n in the \a base to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(qlonglong n, int base)
  Outputs the number \a n in the \a base to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(qulonglong n, int base)
  Outputs the number \a n in the \a base to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(const QJsonObject &object)
  Outputs the JSON object \a object in the compact format to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(const QJsonArray &array)
  Outputs the JSON array \a array in the compact format to the view
  without escape.
*/

/*!
  \fn QString TActionView::echo(const QJsonDocument &doc)
  Outputs the JSON document \a doc in the compact format to the view
  without escape.
*/

/*!
  \fn QString TActionView::eh(long n, int base)
  Outputs the number \a n in the \a base to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(ulong n, int base)
  Outputs the number \a n in the \a base to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(qlonglong n, int base)
  Outputs the number \a n in the \a base to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(qulonglong n, int base)
  Outputs the number \a n in the \a base to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(const QJsonObject &object)
  Outputs the JSON object \a object in the compact format to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(const QJsonArray &array)
  Outputs the JSON array \a array in the compact format to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::eh(const QJsonDocument &doc)
  Outputs the JSON document \a doc in the compact format to the view
  with HTML escape.
*/

/*!
  \fn QString TActionView::fromValue(const QString &str)
  Returns the string to be output for the string \a str.
*/

/*!
  \fn QString TActionView::fromValue(const char *str)
  Returns the string to be output for the string \a str.
*/

/*!
  \fn QString TActionView::fromValue(const QByteArray &str)
  Returns the string to be output for the byte array \a str as a string.
*/

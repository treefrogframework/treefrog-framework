/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsessionmanager.h"
#include "ttextview.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QMetaMethod>
#include <QMetaType>
#include <QMutexLocker>
#include <QTextStream>
#include <TAbstractUser>
#include <TActionContext>
#include <TActionController>
#include <TActionView>
#include <TAppSettings>
#include <TCache>
#include <TDispatcher>
#include <TFormValidator>
#include <TSession>
#include <QMessageAuthenticationCode>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <TWebApplication>
#include <QStringEncoder>

const QString QUEUED_FLASH_SESSION_KEY("_flashVariants");
const QString FLASH_VARS_SESSION_KEY("_activeFlash");
const QString LOGIN_USER_NAME_KEY("_loginUserName");
const QByteArray DEFAULT_CONTENT_TYPE("text/html");

/*!
  \class TActionController
  \brief The TActionController class is the base class of all action
  controllers.

  An action is a public slot of a controller, without return value and with
  up to ten QString arguments. By default the URL
  "/controllername/actionname/arg1/arg2" calls the action \a actionname of the
  class \a ControllernameController; the action \a index is called if the
  action name is omitted. Other URLs are defined in config/routes.cfg.
  Controllers must be registered by the macro T_DEFINE_CONTROLLER.

  \code
  // blogcontroller.h
  class T_CONTROLLER_EXPORT BlogController : public ApplicationController {
      Q_OBJECT
  public slots:
      void index();
      void show(const QString &id);
  };

  // blogcontroller.cpp
  void BlogController::show(const QString &id)
  {
      auto blog = Blog::get(id.toInt());
      texport(blog);  // Exports to the view
      render();       // Renders views/blog/show.erb
  }

  T_DEFINE_CONTROLLER(BlogController)
  \endcode

  A request is processed in the following order:
  \li The session is restored, and the flash variables set at the previous
  request are exported.
  \li The authenticity token is verified if the method is POST, PUT, PATCH or
  DELETE and the CSRF protection is enabled.
  \li preFilter() is called. If it returns false, the action isn't executed.
  \li The action is executed.
  \li postFilter() is called.
  \li The database transactions are committed, or rolled back if
  rollbackTransaction() was called.
  \li The session is stored and the response is sent.

  An action must generate one response by calling one of the functions
  render(), renderText(), renderJson(), sendFile(), redirect() and so on. The
  second and subsequent calls are ignored with a warning message. If no response
  is generated, 404 Not Found is sent.

  If an exception is thrown, the transactions are rolled back and an error is
  sent instead of the generated response: the status code of
  ClientErrorException, 403 for SecurityException or 500 for the others.
  \sa TActionView, TAbstractModel, TSession
*/

/*!
  \brief Constructor.
 */
TActionController::TActionController() :
    TAbstractController()
{
    // Default content type
    setContentType(DEFAULT_CONTENT_TYPE);
}

/*!
  \brief Destructor.
*/
TActionController::~TActionController()
{
}

/*!
  Returns the controller name, i.e. the class name without the suffix
  "Controller".
*/
QString TActionController::name() const
{
    static const QString Postfix = "Controller";

    if (_ctrlName.isEmpty()) {
        _ctrlName = className();
        if (_ctrlName.endsWith(Postfix)) {
            _ctrlName.resize(_ctrlName.length() - Postfix.length());
        }
    }
    return _ctrlName;
}


/*!
  \fn QString TActionController::activeAction() const
  Returns the active action name.
*/

/*!
  Returns the HTTP request being processed.
  \sa THttpRequest::parameter(), THttpRequest::formItems()
*/
const THttpRequest &TActionController::request() const
{
    return context()->httpRequest();
}

/*!
  Returns the HTTP request being processed.
*/
THttpRequest &TActionController::request()
{
    return context()->httpRequest();
}

/*!
  \fn const THttpResponse &TActionController::httpResponse() const
  Returns the HTTP response to be sent. Equivalent to response().
*/

/*!
  \fn THttpResponse &TActionController::httpResponse()
  Returns the HTTP response to be sent. Use it to add HTTP headers.

  \code
  httpResponse().header().setRawHeader("Cache-Control", "no-store");
  \endcode
*/

/*!
  Sets the layout template to \a layout, which is a file name without the
  extension in the views/layouts directory. If no layout is set, the layout of
  the same name as the controller is used, or the layout "application" if it
  doesn't exist. A null string is ignored.
  \sa layout(), setLayoutEnabled()
*/
void TActionController::setLayout(const QString &layout)
{
    if (!layout.isNull()) {
        _layoutName = layout;
    }
}

/*!
  Adds the \a cookie to the HTTP response. The cookie of the same name, domain
  and path is replaced. Returns false if the name of the cookie is empty or
  contains invalid characters.
*/
bool TActionController::addCookie(const TCookie &cookie)
{
    QByteArray name = cookie.name();
    if (name.isEmpty() || name.contains(';') || name.contains(',') || name.contains(' ') || name.contains('\"')) {
        Tf::error("Invalid cookie name: {}", (const char *)name.data());
        return false;
    }

    _cookieJar.addCookie(cookie);
    _response.header().removeAllRawHeaders("Set-Cookie");
    for (auto &ck : (const QList<TCookie> &)_cookieJar.allCookies()) {
        _response.header().addRawHeader("Set-Cookie", ck.toRawForm(QNetworkCookie::Full));
    }
    return true;
}

/*!
  Adds the cookie with the \a name and the \a value to the HTTP response.
  The cookie is valid until \a expire, or until the browser is closed if
  \a expire is invalid. If \a secure is true, the cookie is sent only over
  HTTPS connections. If \a httpOnly is true, scripts can not access the cookie.
  \a sameSite is one of "Strict", "Lax" and "None".
  \sa THttpRequest::cookie()
*/
bool TActionController::addCookie(const QByteArray &name, const QByteArray &value, const QDateTime &expire,
    const QString &path, const QString &domain, bool secure, bool httpOnly,
    const QByteArray &sameSite)
{
    TCookie cookie(name, value);
    cookie.setExpirationDate(expire);
    cookie.setPath(path);
    cookie.setDomain(domain);
    cookie.setSecure(secure);
    cookie.setHttpOnly(httpOnly);
    cookie.setSameSite(sameSite);
    return addCookie(cookie);
}


/*!
  This function overloads addCookie(). The cookie is valid for \a maxAge
  seconds.

  \code
  addCookie("lang", "ja", 86400 * 30);  // for 30 days
  \endcode
*/
bool TActionController::addCookie(const QByteArray &name, const QByteArray &value, int64_t maxAge, const QString &path,
    const QString &domain, bool secure, bool httpOnly, const QByteArray &sameSite)
{
    TCookie cookie(name, value);
    cookie.setMaxAge(maxAge);
    if (maxAge > 0) {
        cookie.setExpirationDate(QDateTime::currentDateTime().addSecs(maxAge));  // For IE11
    }
    cookie.setPath(path);
    cookie.setDomain(domain);
    cookie.setSecure(secure);
    cookie.setHttpOnly(httpOnly);
    cookie.setSameSite(sameSite);
    return addCookie(cookie);
}

/*!
  Returns the authenticity token of the current session, which protects
  against CSRF. A request must have it as the parameter "authenticity_token",
  unless the method is GET, HEAD, OPTIONS, TRACE or QUERY.
  TViewHelper::formTag() outputs it automatically.
  \sa csrfProtectionEnabled(), TViewHelper::inputAuthenticityTag()
*/
QByteArray TActionController::authenticityToken() const
{
    if (TSessionManager::instance().storeType() == QLatin1String("cookie")) {
        QString key = TSessionManager::instance().csrfProtectionKey();
        QByteArray csrfId = session().value(key).toByteArray();

        if (csrfId.isEmpty()) {
            if (csrfProtectionEnabled()) {
                // Throw an exceptioon if CSRF is enabled
                throw RuntimeException("CSRF protectionsession value is empty", __FILE__, __LINE__);
            }
        }
        return csrfId;
    } else {
        QByteArray key = Tf::appSettings()->value(Tf::SessionSecret).toByteArray();
        return QMessageAuthenticationCode::hash(session().id(), key, QCryptographicHash::Sha3_256).toHex();
    }
}

/*!
  Sets the HTTP session to \a session.
 */
void TActionController::setSession(const TSession &session)
{
    _sessionStore = session;
}

/*!
  Sets the information for CSRF protection into the \a session.
  Internal use only.
*/
void TActionController::setCsrfProtectionInto(TSession &session)
{
    if (TSessionManager::instance().storeType() == QLatin1String("cookie")) {
        QString key = TSessionManager::instance().csrfProtectionKey();
        QByteArray val = session.value(key).toByteArray();

        if (val.isEmpty()) {
            session.insert(key, TSessionManager::instance().generateId());  // it's just a random value
        }
    }
}

/*!
  Returns the list of the class names, in lower case, of all available
  controllers.
*/
const QStringList &TActionController::availableControllers()
{
    static QStringList controllers = []() {
        QStringList controllers;
        for (auto it = Tf::objectFactories()->cbegin(); it != Tf::objectFactories()->cend(); ++it) {
            if (it.key().endsWith("controller")) {
                controllers << QString::fromLatin1(it.key());
            }
        }
        std::sort(controllers.begin(), controllers.end());
        return controllers;
    }();
    return controllers;
}


/*!
  Returns the list of the controller names which can't be called by a URL.
  Internal use only.
*/
const QStringList &TActionController::disabledControllers()
{
    static const QStringList disabledNames = {"application"};
    return disabledNames;
}


/*!
  Returns the key of the session with which the identity key of the logged-in
  user is associated. Internal use only.
*/
QString TActionController::loginUserNameKey()
{
    return LOGIN_USER_NAME_KEY;
}

/*!
  Verifies the authenticity token of the HTTP request \a request.
  Internal use only.
*/
bool TActionController::verifyRequest(const THttpRequest &request) const
{
    if (!csrfProtectionEnabled()) {
        tSystemWarn("Skipped verifying authenticity token : {}", request.header().path().data());
        return true;
    }

    if (TSessionManager::instance().storeType() != QLatin1String("cookie")) {
        if (session().id().isEmpty()) {
            throw SecurityException("Request Forgery Protection requires a valid session", __FILE__, __LINE__);
        }
    }

    QByteArray postAuthToken = request.parameter("authenticity_token").toLatin1();
    if (postAuthToken.isEmpty()) {
        throw SecurityException("Authenticity token is empty", __FILE__, __LINE__);
    }

    tSystemDebug("postAuthToken: {}", (const char*)postAuthToken.data());
    bool res = (postAuthToken == authenticityToken());
    if (res) {
        tSystemDebug("Verified authenticity token : {}", request.header().path().data());
    }
    return res;
}

/*!
  Renders the template of the action \a action of this controller with the
  layout \a layout. The active action is used if \a action is empty, and
  the default layout if \a layout is null. Returns false if a response has
  been generated already or there is no such template.

  \code
  render();         // views/blog/show.erb in the action 'show' of BlogController
  render("entry");  // views/blog/entry.erb
  \endcode
  \sa renderTemplate(), setLayout(), texport()
*/
bool TActionController::render(const QString &action, const QString &layout)
{
    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '.' + activeAction()));
        return false;
    }
    _rendered = RenderState::Rendered;

    // Creates view-object and displays it
    TDispatcher<TActionView> viewDispatcher(viewClassName(action));
    setLayout(layout);
    _response.setBody(renderView(viewDispatcher.object()));
    return !response().isBodyNull();
}

/*!
  Renders the template given by \a templateName with the layout \a layout.
  \a templateName is a string in the format "controller/action", such as
  "blog/index", therefore templates of other controllers are also available.
  \sa render()
*/
bool TActionController::renderTemplate(const QString &templateName, const QString &layout)
{
    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '#' + activeAction()));
        return false;
    }
    _rendered = RenderState::Rendered;

    // Creates view-object and displays it
    QStringList names = templateName.split("/");
    if (names.count() != 2) {
        Tf::error("Invalid patameter: {}", templateName);
        return false;
    }
    TDispatcher<TActionView> viewDispatcher(viewClassName(names[0], names[1]));
    setLayout(layout);
    _response.setBody(renderView(viewDispatcher.object()));
    return (!response().isBodyNull());
}

/*!
  Renders the \a text. If \a layoutEnable is true, it is rendered with the
  layout \a layout; by default no layout is used. The content type is
  "text/plain" unless setContentType() has been called with another type than
  "text/html".

  The \a text is not escaped.
  \sa THttpUtility::htmlEscape()
*/
bool TActionController::renderText(const QString &text, bool layoutEnable, const QString &layout)
{
    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '#' + activeAction()));
        return false;
    }
    _rendered = RenderState::Rendered;

    if (contentType() == DEFAULT_CONTENT_TYPE) {
        setContentType(QByteArrayLiteral("text/plain"));
    }

    // Creates TTextView object and displays it
    setLayout(layout);
    setLayoutEnabled(layoutEnable);
    TTextView *view = new TTextView(text);
    _response.setBody(renderView(view));
    delete view;
    return (!_response.isBodyNull());
}


static QDomElement createDomElement(const QString &name, const QVariantMap &map, QDomDocument &document)
{
    QDomElement element = document.createElement(name);

    for (auto it = map.begin(); it != map.end(); ++it) {
        QDomElement tag = document.createElement(it.key());
        element.appendChild(tag);

        QDomText text = document.createTextNode(it.value().toString());
        tag.appendChild(text);
    }
    return element;
}

/*!
  Renders the XML document \a document. The content type is "text/xml".
*/
bool TActionController::renderXml(const QDomDocument &document)
{
    QByteArray xml;
    QTextStream ts(&xml);

    ts.setEncoding(QStringConverter::Utf8);
    document.save(ts, 1, QDomNode::EncodingFromTextStream);
    return sendData(xml, "text/xml");
}

/*!
  Renders the \a map as an XML document, in which the key of each item is
  used as a tag name. The values must be convertible to a string.
*/
bool TActionController::renderXml(const QVariantMap &map)
{
    QDomDocument doc;
    QDomElement root = doc.createElement("map");

    doc.appendChild(root);
    root.appendChild(createDomElement("map", map, doc));
    return renderXml(doc);
}

/*!
  Renders the \a list as an XML document. Each item of the list must be
  a QVariantMap.
*/
bool TActionController::renderXml(const QVariantList &list)
{
    QDomDocument doc;
    QDomElement root = doc.createElement("list");
    doc.appendChild(root);

    for (auto &var : list) {
        QVariantMap map = var.toMap();
        root.appendChild(createDomElement("map", map, doc));
    }
    return renderXml(doc);
}

/*!
  Renders the \a list of strings as an XML document.
*/
bool TActionController::renderXml(const QStringList &list)
{
    QDomDocument doc;
    QDomElement root = doc.createElement("list");
    doc.appendChild(root);

    for (auto &str : list) {
        QDomElement tag = doc.createElement("string");
        root.appendChild(tag);
        QDomText text = doc.createTextNode(str);
        tag.appendChild(text);
    }

    return renderXml(doc);
}

/*!
  Renders the template of the \a action with the \a layout and caches the
  response body with the \a key for \a seconds. To use this function, enable
  the cache module in application.ini.

  \code
  void BlogController::index()
  {
      if (!renderOnCache("blog_index")) {
          auto blogList = Blog::getAll();
          texport(blogList);
          renderAndCache("blog_index", 60);
      }
  }
  \endcode

  Don't cache pages which differ for each user or contain a form, because the
  authenticity token is also cached.
  \sa render(), renderOnCache(), removeCache()
*/
bool TActionController::renderAndCache(const QByteArray &key, int seconds, const QString &action, const QString &layout)
{
    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '.' + activeAction()));
        return false;
    }

    render(action, layout);
    if ((int)_rendered > 0) {
        QByteArray responseMsg = response().body();
        Tf::cache()->set(key, responseMsg, seconds);
    }
    return (bool)_rendered;
}

/*!
  Renders the response body cached with the \a key. Returns false without
  generating a response if no item with the \a key is found or has expired. To
  use this function, enable the cache module in application.ini.
  \sa renderAndCache()
*/
bool TActionController::renderOnCache(const QByteArray &key)
{
    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '.' + activeAction()));
        return false;
    }

    auto responseMsg = Tf::cache()->get(key);
    if (responseMsg.isEmpty()) {
        return false;
    }

    _response.setBody(responseMsg);
    _rendered = RenderState::Rendered;
    return (bool)_rendered;
}

/*!
  Removes the response body with the \a key from the cache.
  \sa renderAndCache(), renderOnCache()
*/
void TActionController::removeCache(const QByteArray &key)
{
    Tf::cache()->remove(key);
}

/*!
  Returns the string rendered with the template given by \a templateName
  without layout. \a templateName is a string in the format "controller/action".
  The exported variables and \a vars are available in the template; the ones of
  \a vars take precedence. It doesn't generate a response.
  \sa TActionView::renderPartial()
*/
QString TActionController::getRenderingData(const QString &templateName, const QVariantMap &vars)
{
    // Creates view-object
    QStringList names = templateName.split("/");
    if (names.count() != 2) {
        Tf::error("Invalid patameter: {}", templateName);
        return QString();
    }

    TDispatcher<TActionView> viewDispatcher(viewClassName(names[0], names[1]));
    TActionView *view = viewDispatcher.object();
    if (!view) {
        return QString();
    }

    QVariantMap map = allVariants();
    for (auto it = vars.begin(); it != vars.end(); ++it) {
        map.insert(it.key(), it.value());  // item's value of same key is replaced
    }

    view->setController(this);
    view->setVariantMap(map);
    return view->toString();
}

/*!
  Returns the data rendered with the \a view and the current layout.
  Internal use only.
*/
QByteArray TActionController::renderView(TActionView *view)
{
    if (!view) {
        tSystemError("view null pointer.  action:{}", activeAction());
        return QByteArray();
    }
    view->setController(this);
    view->setVariantMap(allVariants());

    if (!layoutEnabled()) {
        // Renders without layout
        tSystemDebug("Renders without layout");
        return QStringEncoder(Tf::app()->encodingForHttpOutput()).encode(view->toString());
    }

    // Displays with layout
    QString lay = (layout().isNull()) ? name().toLower() : layout().toLower();
    TDispatcher<TActionView> layoutDispatcher(layoutClassName(lay));
    TActionView *layoutView = layoutDispatcher.object();

    TDispatcher<TActionView> defLayoutDispatcher(layoutClassName(QLatin1String("application")));
    if (!layoutView) {
        if (!layout().isNull()) {
            tSystemDebug("Not found layout: {}", layout());
            return QByteArray();
        } else {
            // Use default layout
            layoutView = defLayoutDispatcher.object();
            if (!layoutView) {
                tSystemDebug("Not found default layout. Renders without layout.");
                return QStringEncoder(Tf::app()->encodingForHttpOutput()).encode(view->toString());
            }
        }
    }

    // Renders layout
    layoutView->setVariantMap(allVariants());
    layoutView->setController(this);
    layoutView->setSubActionView(view);
    return QStringEncoder(Tf::app()->encodingForHttpOutput()).encode(layoutView->toString());
}

/*!
  Renders the static error page "[statusCode].html" in the \a public directory
  with the \a statusCode. Sends an empty body and returns false if the file
  doesn't exist.

  If the Accept header of the request asks for JSON, sends an error in JSON
  (application/problem+json, RFC 9457) instead of the page and returns true.

  \code
  if (blog.isNull()) {
      renderErrorResponse(Tf::StatusCode::NotFound);  // public/404.html
      return;
  }
  \endcode
*/
bool TActionController::renderErrorResponse(Tf::StatusCode statusCode)
{
    bool ret = false;

    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '#' + activeAction()));
        return ret;
    }

    QByteArray json;
    if ((int)statusCode >= 400) {
        json = TActionContext::createJsonError(statusCode, httpRequest().header(), _response.header());
    }

    QString file = Tf::app()->publicPath() + QString::number((int)statusCode) + QLatin1String(".html");
    if (!json.isEmpty()) {
        _response.setBody(json);
        ret = true;
    } else if (QFileInfo(file).exists()) {
        ret = sendFile(file, "text/html", "", false);
    } else {
        _response.setBody("");
    }
    setStatusCode(statusCode);
    _rendered = RenderState::Rendered;
    return ret;
}

/*!
  Renders 401 Unauthorized with the header WWW-Authenticate of the Bearer scheme
  (RFC 6750), whose realm is \a realm. The body and the return value are the same
  as those of renderErrorResponse().

  The error code "invalid_token" is included only if the request has a Bearer
  token. If the user is authenticated but has no permission, use
  renderErrorResponse(Tf::StatusCode::Forbidden) instead.

  \code
  bool ApiBlogController::preFilter()
  {
      if (!isValidToken(request().bearerToken())) {  // function of the application
          renderUnauthorized();
          return false;
      }
      return true;
  }
  \endcode
  \sa THttpRequest::bearerToken()
*/
bool TActionController::renderUnauthorized(const QByteArray &realm)
{
    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '#' + activeAction()));
        return false;
    }

    QByteArray challenge = "Bearer realm=\"";
    for (char c : realm) {
        if (c == '"' || c == '\\') {
            challenge += '\\';
        }
        if ((uchar)c >= 0x20 && c != 0x7f) {  // Except control characters
            challenge += c;
        }
    }
    challenge += '"';

    for (const auto &field : httpRequest().header().rawHeaders(QByteArrayLiteral("Authorization"))) {
        const QByteArray scheme = field.trimmed().split(' ').first().toLower();
        if (scheme == "bearer") {
            challenge += ", error=\"invalid_token\"";
            break;
        }
    }

    _response.header().setRawHeader(QByteArrayLiteral("WWW-Authenticate"), challenge);
    return renderErrorResponse(Tf::StatusCode::Unauthorized);
}

/*!
  Renders an error of an API in the format of RFC 9457 (Problem Details). The
  content type is "application/problem+json", regardless of the Accept header.

  The \a problem is sent as it is. If its member "status" is a status code of an
  error, it's set to the response too; otherwise use setStatusCode(). To return
  an error without details, in JSON or HTML according to the client, use
  renderErrorResponse().

  \code
  renderProblemDetails({
      {"type", "about:blank"},
      {"title", "Conflict"},
      {"status", (int)Tf::StatusCode::Conflict},
      {"detail", "Updated by another request"},
  });
  \endcode
*/
bool TActionController::renderProblemDetails(const QJsonObject &problem)
{
    if (!sendData(QJsonDocument(problem).toJson(QJsonDocument::Compact), "application/problem+json")) {
        return false;
    }

    const int status = problem["status"].toInt();
    if (status >= 400 && status < 600) {
        setStatusCode((Tf::StatusCode)status);
    }
    return true;
}

/*!
  Returns the layout class name. Internal use.
 */
QString TActionController::layoutClassName(const QString &layout)
{
    return QLatin1String("layouts_") + layout + QLatin1String("View");
}

/*!
  Returns the class name of the partial view. Internal use.
 */
QString TActionController::partialViewClassName(const QString &partial)
{
    return QLatin1String("partial_") + partial + QLatin1String("View");
}

/*!
  Redirects to the \a url with the \a statusCode, 302 Found by default. The
  variables set by setFlash() are passed to the redirected action. This
  function doesn't exit the action, so return if necessary.

  \code
  tflash(message);
  redirect(urla("show", blog.id()));
  \endcode

  Do not pass a URL given by a user without checking it.
  \sa url(), urla(), setFlash()
*/
void TActionController::redirect(const QUrl &url, Tf::StatusCode statusCode)
{
    if ((int)_rendered > 0) {
        Tf::error("Unable to redirect. Has rendered already: {}", (className() + '#' + activeAction()));
        return;
    }
    _rendered = RenderState::Rendered;

    setStatusCode(statusCode);
    _response.header().setRawHeader("Location", url.toEncoded());
    _response.setBody(QByteArray("<html><body>redirected.</body></html>"));
    setContentType("text/html");

    // Enable flash-variants
    QVariant var;
    var.setValue(_flashVars);
    _sessionStore.insert(QUEUED_FLASH_SESSION_KEY, var);
}

/*!
  Sends the file \a filePath with the \a contentType as an HTTP response. If
  \a name is not empty, the browser downloads the file with that name. If
  \a autoRemove is true, the file is removed after the response is sent.
  \sa sendData(), setAutoRemove()
*/
bool TActionController::sendFile(const QString &filePath, const QByteArray &contentType, const QString &name, bool autoRemove)
{
    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '#' + activeAction()));
        return false;
    }
    _rendered = RenderState::Rendered;

    if (!name.isEmpty()) {
        QByteArray filename;
        filename += "attachment; filename=\"";
        filename += name.toUtf8();
        filename += '"';
        _response.header().setRawHeader("Content-Disposition", filename);
    }

    _response.setBodyFile(filePath);
    setContentType(contentType);

    if (autoRemove) {
        setAutoRemove(filePath);
    }
    return true;
}

/*!
  Sends the \a data with the \a contentType as an HTTP response. If \a name is
  not empty, the browser downloads it as a file with that name.
  \sa sendFile()
*/
bool TActionController::sendData(const QByteArray &data, const QByteArray &contentType, const QString &name)
{
    if ((int)_rendered > 0) {
        Tf::warn("Has rendered already: {}", (className() + '#' + activeAction()));
        return false;
    }
    _rendered = RenderState::Rendered;

    if (!name.isEmpty()) {
        QByteArray filename;
        filename += "attachment; filename=\"";
        filename += name.toUtf8();
        filename += '"';
        _response.header().setRawHeader("Content-Disposition", filename);
    }

    _response.setBody(data);
    setContentType(contentType);
    return true;
}

/*!
  Exports all the flash variables set at the previous request.
  Internal use only.
*/
void TActionController::exportAllFlashVariants()
{
    _sessionStore.remove(FLASH_VARS_SESSION_KEY);

    QVariant var = _sessionStore.take(QUEUED_FLASH_SESSION_KEY);
    if (!var.isNull()) {
        exportVariants(var.toMap());
        _sessionStore.insert(FLASH_VARS_SESSION_KEY, var);
    }
}


/*!
  Returns all the flash variables set at the previous request. They have been
  exported for the view already, so it isn't usually needed to call it.
  \sa setFlash()
*/
QVariantMap TActionController::flashVariants() const
{
    return _sessionStore.value(FLASH_VARS_SESSION_KEY).toMap();
}


/*!
  Returns the flash variable for the \a key set at the previous request, or
  an invalid QVariant if not found.
  \sa setFlash()
*/
QVariant TActionController::flashVariant(const QString &key) const
{
    return _sessionStore.value(FLASH_VARS_SESSION_KEY).toMap().value(key);
}


/*!
  Returns all the flash variables set at the previous request as a JSON
  object.
  \sa flashVariants()
*/
QJsonObject TActionController::flashVariantsJson() const
{
    return QJsonObject::fromVariantMap(flashVariants());
}


/*!
  Returns the flash variable for the \a key as a JSON object. The variable must
  be convertible to QVariantMap.
  \sa flashVariant()
*/
QJsonObject TActionController::flashVariantJson(const QString &key) const
{
    return QJsonObject::fromVariantMap(flashVariant(key).toMap());
}

/*!
  Validates the access of the \a user to the active action. Returns true if it
  is allowed by the rules set in setAccessRules(); otherwise returns false.
  If \a user is null or its identityKey() is empty, the access is validated as
  the one of an unauthenticated user.

  \code
  bool ApplicationController::preFilter()
  {
      auto user = User::getByIdentityKey(identityKeyOfLoginUser());
      if (!validateAccess(&user)) {
          renderErrorResponse(Tf::StatusCode::Forbidden);
          return false;
      }
      return true;
  }
  \endcode
  \sa setAccessRules(), TAccessValidator
*/
bool TActionController::validateAccess(const TAbstractUser *user)
{
    if (TAccessValidator::accessRules.isEmpty()) {
        setAccessRules();
    }
    return TAccessValidator::validate(user, this);
}

/*!
  Logs the \a user in, i.e. stores the identity key of the \a user into the
  session. Returns false if \a user is null or its identity key is empty. It
  doesn't check a password, so authenticate the user before calling it.

  \code
  void AccountController::login()
  {
      auto user = User::authenticate(request().formItemValue("username"), request().formItemValue("password"));
      if (!user.isNull()) {
          userLogin(&user);
          redirect(QUrl("/"));
      } else {
          QString message = "Login failed";
          texport(message);
          render("form");
      }
  }
  \endcode

  This is a virtual function.
  \sa userLogout(), isUserLoggedIn(), identityKeyOfLoginUser()
*/
bool TActionController::userLogin(const TAbstractUser *user)
{
    if (!user) {
        tSystemError("userLogin: null specified");
        return false;
    }

    if (user->identityKey().isEmpty()) {
        tSystemError("userLogin: identityKey empty");
        return false;
    }

    if (isUserLoggedIn()) {
        tSystemWarn("userLogin: Duplicate login detected. Force logout [user:{}]", identityKeyOfLoginUser());
    }

    session().insert(LOGIN_USER_NAME_KEY, user->identityKey());
    return true;
}

/*!
  Logs the user out, i.e. removes the identity key from the session. The other
  values in the session remain; call TSession::reset() to clear them.

  This is a virtual function.
  \sa userLogin()
*/
void TActionController::userLogout()
{
    session().take(LOGIN_USER_NAME_KEY);
}

/*!
  Returns true if a user is logged in; otherwise returns false.

  This is a virtual function.
  \sa userLogin()
*/
bool TActionController::isUserLoggedIn() const
{
    return session().contains(LOGIN_USER_NAME_KEY);
}

/*!
  Returns the identity key of the logged-in user, i.e. the value of
  TAbstractUser::identityKey(). Returns an empty string if no user is logged in.

  This is a virtual function.
  \sa userLogin()
*/
QString TActionController::identityKeyOfLoginUser() const
{
    return session().value(LOGIN_USER_NAME_KEY).toString();
}

/*!
  Sets the file \a filePath to be removed automatically after the HTTP response
  is sent.
  \sa sendFile()
*/
void TActionController::setAutoRemove(const QString &filePath)
{
    if (!filePath.isEmpty() && !_autoRemoveFiles.contains(filePath)) {
        _autoRemoveFiles << filePath;
    }
}

/*!
  Returns the IP address of the peer of the connection. If the server is behind
  a reverse proxy, it is the address of the proxy; to get the address of the
  original client, use THttpRequest::originatingClientAddress().
*/
QHostAddress TActionController::clientAddress() const
{
    return context()->clientAddress();
}

/*!
  Sets the flash variable of the \a name to the \a value. When redirect() is
  called, it is passed to the redirected action and exported for the view. It
  is available only once at the next request.

  \code
  setFlash("message", "Created successfully.");
  redirect(urla("index"));
  // In the view of 'index':  <%$ message %>
  \endcode
  \sa tflash(), redirect(), flashVariant()
*/
void TActionController::setFlash(const QString &name, const QVariant &value)
{
    if (value.isValid()) {
        _flashVars.insert(name, value);
    } else {
        tSystemWarn("An invalid QVariant object for setFlash(), name:{}", name);
    }
}

/*!
  Sets the messages of the validation errors of \a v to flash variables, which
  name is composed of the \a prefix and the key of the error.
  \sa exportValidationErrors()
*/
void TActionController::setFlashValidationErrors(const TFormValidator &v, const QString &prefix)
{
    for (auto &key : (const QStringList &)v.validationErrorKeys()) {
        QString msg = v.errorMessage(key);
        setFlash(prefix + key, msg);
    }
}


/*!
  Closes the WebSocket of the ID \a socket with the \a closeCode after the
  action finishes.
  \sa publish(), TWebSocketEndpoint::close()
*/
void TActionController::closeWebSocket(int socket, int closeCode)
{
    QVariantList info;
    info << socket << closeCode;
    _taskList << qMakePair((int)SendCloseTo, QVariant(info));
}


/*!
  Sends the \a text to all the WebSockets subscribing to the \a topic after the
  action finishes.
  \sa TWebSocketEndpoint::subscribe()
*/
void TActionController::publish(const QString &topic, const QString &text)
{
    QVariantList info;
    info << topic << text;
    _taskList << qMakePair((int)PublishText, QVariant(info));
}


/*!
  Sends the \a binary data to all the WebSockets subscribing to the \a topic
  after the action finishes.
  \sa TWebSocketEndpoint::subscribe()
*/
void TActionController::publish(const QString &topic, const QByteArray &binary)
{
    QVariantList info;
    info << topic << binary;
    _taskList << qMakePair((int)PublishBinary, QVariant(info));
}

/*!
  Sends the response immediately and closes the connection, and then continues
  the action. Use it for time-consuming processing whose result isn't needed for
  the response. It does nothing if no response has been generated.

  postFilter() is called, and the transactions are committed and the session is
  stored at this time.

  The response isn't changed by an exception thrown after this function; it is
  only written to the application log, and the changes to the database since then
  are rolled back.

  \code
  void MailController::send()
  {
      renderText("Accepted");
      flushResponse();
      sendAllMails();  // Takes a long time
  }
  \endcode
*/
void TActionController::flushResponse()
{
    if (_rendered == RenderState::Rendered) {
        context()->flushResponse(this, true);
        _rendered = RenderState::DataSent;
    }
}


/*!
  Clears all the data of the controller. Internal use only.
*/
void TActionController::reset()
{
    TAccessValidator::clear();
    _ctrlName.clear();
    _actionName.clear();
    _args.clear();
    _statCode = (int)Tf::StatusCode::OK;  // 200 OK
    _rendered = RenderState::NotRendered;
    _layoutEnable  = true;
    _layoutName.clear();
    _response.clear();
    _flashVars.clear();
    _sessionStore.reset();
    _cookieJar.clear();
    _rollback = false;
    _autoRemoveFiles.clear();
    _taskList.clear();
}

/*!
  Renders the JSON \a document. The content type is
  "application/json; charset=utf-8". Use setStatusCode() to set a status code.
*/
bool TActionController::renderJson(const QJsonDocument &document)
{
    return sendData(document.toJson(QJsonDocument::Compact), "application/json; charset=utf-8");
}

/*!
  Renders the JSON \a object.

  \code
  renderJson(QJsonObject {{"id", 1}, {"title", "Hello"}});
  \endcode
*/
bool TActionController::renderJson(const QJsonObject &object)
{
    return renderJson(QJsonDocument(object));
}

/*!
  Renders the JSON \a array.
*/
bool TActionController::renderJson(const QJsonArray &array)
{
    return renderJson(QJsonDocument(array));
}

/*!
  Renders the \a map as a JSON object.

  \code
  renderJson(blog.toVariantMap());
  \endcode
*/
bool TActionController::renderJson(const QVariantMap &map)
{
    return renderJson(QJsonObject::fromVariantMap(map));
}

/*!
  Renders the \a list as a JSON array. To render a list of models, convert it
  by tfConvertToJsonArray() and call renderJson(const QJsonArray &).

  \code
  renderJson(tfConvertToJsonArray(Blog::getAll()));
  \endcode
*/
bool TActionController::renderJson(const QVariantList &list)
{
    return renderJson(QJsonArray::fromVariantList(list));
}

/*!
  Renders the \a list of strings as a JSON array.
*/
bool TActionController::renderJson(const QStringList &list)
{
    return renderJson(QJsonArray::fromStringList(list));
}

/*!
  Renders the \a variant as CBOR data with the encoding option \a opt. The
  content type is "application/cbor".
*/
bool TActionController::renderCbor(const QVariant &variant, QCborValue::EncodingOptions opt)
{
    return renderCbor(QCborValue::fromVariant(variant), opt);
}

/*!
  Renders the \a map as CBOR data with the encoding option \a opt.
*/
bool TActionController::renderCbor(const QVariantMap &map, QCborValue::EncodingOptions opt)
{
    return renderCbor(QCborMap::fromVariantMap(map), opt);
}

/*!
  Renders the \a hash as CBOR data with the encoding option \a opt.
*/
bool TActionController::renderCbor(const QVariantHash &hash, QCborValue::EncodingOptions opt)
{
    return renderCbor(QCborMap::fromVariantHash(hash), opt);
}

/*!
  Renders the CBOR \a value with the encoding option \a opt.
*/
bool TActionController::renderCbor(const QCborValue &value, QCborValue::EncodingOptions opt)
{
    QCborValue val = value;
    return sendData(val.toCbor(opt), "application/cbor");
}

/*!
  Renders the CBOR \a map with the encoding option \a opt.
*/
bool TActionController::renderCbor(const QCborMap &map, QCborValue::EncodingOptions opt)
{
    return renderCbor(map.toCborValue(), opt);
}

/*!
  Renders the CBOR \a array with the encoding option \a opt.
*/
bool TActionController::renderCbor(const QCborArray &array, QCborValue::EncodingOptions opt)
{
    return renderCbor(array.toCborValue(), opt);
}

/*!
  \fn const TSession &TActionController::session() const
  Returns the current HTTP session, which holds data for each visitor.
  \sa sessionEnabled()
*/

/*!
  \fn TSession &TActionController::session()
  Returns the current HTTP session, which holds data for each visitor. The
  changes are stored after the action finishes.

  \code
  session().insert("cart", cartId);
  int cartId = session().value("cart").toInt();
  \endcode
  \sa sessionEnabled()
*/

/*!
  \fn virtual bool TActionController::sessionEnabled() const
  Returns true if the HTTP session is enabled. The default implementation
  returns true. Reimplement this function to return false to disable the
  session, for example for a Web API. The CSRF protection, flash variables and
  login functions don't work without the session.
  \sa session(), csrfProtectionEnabled()
*/

/*!
  Returns true if the CSRF protection is enabled for the actions of the
  controller. The default implementation returns the value of the setting
  EnableCsrfProtectionModule in application.ini. Reimplement this function to
  enable or disable the protection regardless of the setting. It requires the
  session.
  \sa sessionEnabled(), exceptionActionsOfCsrfProtection(), authenticityToken()
*/
bool TActionController::csrfProtectionEnabled() const
{
    static const bool enabled = Tf::appSettings()->value(Tf::EnableCsrfProtectionModule).toBool();
    return enabled;
}

/*!
  \fn virtual QStringList TActionController::exceptionActionsOfCsrfProtection() const
  Returns the names of the actions excluded from the CSRF protection. The
  default implementation returns an empty list. Reimplement this function to
  exclude actions.
  \sa csrfProtectionEnabled()
*/

/*!
  \fn virtual bool TActionController::transactionEnabled() const
  Returns true if the transactions of SQL databases are enabled. The default
  implementation returns true, and a transaction begins when the database is
  used first in the action, and is committed after the action. Reimplement
  this function to return false to disable it, i.e. each query is committed
  automatically.
  \sa rollbackTransaction()
*/

/*!
  \fn void TActionController::setLayoutEnabled(bool enable)
  Enables the layout if \a enable is true; otherwise disables it. It is enabled
  by default.
  \sa layoutEnabled(), setLayout()
*/

/*!
  \fn void TActionController::setLayoutDisabled(bool disable)
  Disables the layout if \a disable is true; otherwise enables it. The layout is
  enabled by default.
  \sa setLayoutEnabled()
*/

/*!
  \fn QString TActionController::layout() const
  Returns the name of the layout template set by setLayout(), or a null string
  if it isn't set.
  \sa setLayout()
*/

/*!
  \fn bool TActionController::layoutEnabled() const
  Returns true if the layout is enabled; otherwise returns false.
  \sa setLayoutEnabled()
*/


/*!
  \fn void TActionController::setStatusCode(Tf::StatusCode code)
  Sets the status code of the HTTP response to \a code. The default is
  Tf::StatusCode::OK.
  \sa statusCode(), renderErrorResponse()
*/

/*!
  \fn Tf::StatusCode TActionController::statusCode() const
  Returns the status code of the HTTP response to be sent.
  \sa setStatusCode()
*/

/*!
  \fn virtual bool TActionController::preFilter()
  This function is called before each action. The default implementation
  returns true. Reimplement it for processing common to the actions, such as
  authentication. If it returns false, the action isn't executed, so generate a
  response in it.

  \code
  bool ApplicationController::preFilter()
  {
      if (!isUserLoggedIn() && name() != "Account") {
          redirect(url("Account", "form"));
          return false;
      }
      return true;
  }
  \endcode
  \sa postFilter()
*/

/*!
  \fn virtual void TActionController::postFilter()
  This function is called after each action, before the transactions are
  committed and the response is sent. It is called even if preFilter() returned
  false, but not if an exception was thrown. The default implementation does
  nothing.
  \sa preFilter()
*/

/*!
  \fn void TActionController::rollbackTransaction()
  Rolls back the transactions of all the SQL databases after the action
  finishes, instead of committing them. The action itself continues.

  \code
  if (!order.create() || !stock.update()) {
      rollbackTransaction();
      renderErrorResponse(Tf::StatusCode::InternalServerError);
      return;
  }
  \endcode
  \sa transactionEnabled()
*/

/*!
  \fn bool TActionController::rollbackRequested() const
  Returns true if rollbackTransaction() was called. Internal use only.
*/

/*!
  \fn QByteArray TActionController::contentType() const
  Returns the content type of the response.
*/

/*!
  \fn void TActionController::setContentType(const QByteArray &type)
  Sets the content type of the response to \a type. The default is "text/html".
  The charset is added to it if it begins with "text".
*/

/*!
  \fn virtual void TActionController::setAccessRules()
  Sets the rules of access to the actions of this controller. Reimplement this
  function by using the functions of TAccessValidator. It is called by
  validateAccess().

  \code
  void BlogController::setAccessRules()
  {
      setDenyDefault(true);
      setAllowGroup("admin", {"index", "show", "create", "save", "remove"});
      setAllowGroup("guest", {"index", "show"});
  }
  \endcode
  \sa validateAccess(), TAccessValidator
*/

/*!
  \fn QStringList TActionController::arguments() const
  Returns the arguments of the active action, which are given by the URL.
*/

/*!
  \fn THttpRequest &TActionController::httpRequest()
  Returns the HTTP request being processed. Equivalent to request().
*/

/*!
  \fn const THttpResponse &TActionController::response() const
  Returns the HTTP response to be sent.
*/

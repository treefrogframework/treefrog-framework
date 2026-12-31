/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tabstractwebsocket.h"
#include "tcorspolicy.h"
#include "thttpsocket.h"
#include "tpublisher.h"
#include "tsessionmanager.h"
#include "tsystemglobal.h"
#include "turlroute.h"
#include <QHostAddress>
#include <QSet>
#include <QtCore>
#include <TActionContext>
#include <TfCore>
#include <TActionController>
#include <TAppSettings>
#include <TDispatcher>
#include <THttpRequest>
#include <THttpResponse>
#include <THttpUtility>
#include <TSessionStore>
#include <TWebApplication>
#include <thread>


namespace {
// Stores a pointer to current action context into TLS
thread_local TActionContext *actionContextPtrTls = nullptr;

// Returns true if the Accept header explicitly requests JSON, that is
// application/json or a type with the suffix '+json', and doesn't prefer HTML to
// it. A wildcard alone isn't regarded as a request for JSON.
bool isJsonRequested(const THttpRequestHeader &header)
{
    double json = 0;
    double html = 0;
    int htmlSpecificity = 0;  // The most specific range has precedence (RFC 9110, section 12.5.1)

    const QByteArrayList ranges = header.rawHeaders(QByteArrayLiteral("Accept")).join(',').toLower().split(',');
    for (const auto &range : ranges) {
        const QByteArrayList params = range.split(';');
        const QByteArray type = params.first().trimmed();

        double quality = 1;
        for (int i = 1; i < params.count(); ++i) {
            const QByteArray param = params[i].trimmed();
            if (param.startsWith("q=")) {
                quality = param.mid(2).toDouble();  // 0 if invalid
                break;
            }
        }

        if (type == "application/json" || (type.startsWith("application/") && type.endsWith("+json"))) {
            json = std::max(json, quality);
        } else {
            const int specificity = (type == "text/html") ? 3 : (type == "text/*") ? 2 : (type == "*/*") ? 1 : 0;
            if (specificity > htmlSpecificity) {
                htmlSpecificity = specificity;
                html = quality;
            }
        }
    }
    return json > 0 && json >= html;
}

}

/*!
  \class TActionContext
  \brief The TActionContext class is the base class of contexts for
  action controllers.
*/


TActionContext::TActionContext() :
    TDatabaseContext()
{
    //tSystemDebug("TActionContext::TActionContext ptr:{}", (quint64)this);
}


TActionContext::~TActionContext()
{
    release();
    //tSystemDebug("TActionContext::~TActionContext ptr:{}", (quint64)this);
}


static bool directViewRenderMode()
{
    static const int mode = (int)Tf::appSettings()->value(Tf::DirectViewRenderMode).toBool();
    return (bool)mode;
}


// Methods whose requests must have the authenticity token
static bool isCsrfProtectedMethod(Tf::HttpMethod method)
{
    switch (method) {
    case Tf::HttpMethod::Get:
    case Tf::HttpMethod::Head:
    case Tf::HttpMethod::Options:
    case Tf::HttpMethod::Trace:
    case Tf::HttpMethod::Query:  // Safe method. HTML forms can't send it
        return false;
    default:
        return true;
    }
}


void TActionContext::execute(THttpRequest &request)
{
    // App parameters
    static const int64_t LimitRequestBodyBytes = Tf::appSettings()->value(Tf::LimitRequestBody).toLongLong();
    static const uint ListenPort = Tf::appSettings()->value(Tf::ListenPort).toUInt();
    static const bool EnableCsrfProtectionModuleFlag = Tf::appSettings()->value(Tf::EnableCsrfProtectionModule).toBool();
    static const bool SessionAutoIdRegeneration = Tf::appSettings()->value(Tf::SessionAutoIdRegeneration).toBool();

    THttpResponseHeader responseHeader;
    bool responded = false;  // The response of the action has been written
    bool flushed = false;  // The action sent the response and the access log by flushResponse()
    _immediateResponse = false;

    // Responds with an error, instead of the response of the action unless it has been written.
    // The message of the exception must not be included in the response
    auto responseError = [&](int statusCode) {
        _currController = nullptr;  // Deleted already
        flushed = _immediateResponse;

        try {
            // Not to be committed by the next request of the connection
            rollbackTransactions();
            releaseKvsDatabases();

            if (responded || flushed) {
                return;
            }

            if (statusCode >= Tf::StatusCode::InternalServerError) {
                _immediateResponse = true;  // Closes the connection after the response
            }
            THttpResponseHeader header;
            _accessLogger.setStatusCode(statusCode);
            _accessLogger.setResponseBytes(0);
            _accessLogger.setResponseBytes(writeResponse(static_cast<Tf::StatusCode>(statusCode), header));
        } catch (std::exception &e) {
            Tf::error("Failed to respond with an error: {}", e.what());
            tSystemError("Failed to respond with an error: {}", e.what());
            closeSocket();
        }
    };

    try {
        _httpRequest = &request;
        const THttpRequestHeader &reqHeader = _httpRequest->header();

        // Access log
        if (Tf::isAccessLoggerAvailable()) {
            QByteArray firstLine;
            firstLine.reserve(200);
            firstLine += reqHeader.method();
            firstLine += ' ';
            firstLine += reqHeader.path();
            firstLine += QStringLiteral(" HTTP/%1.%2").arg(reqHeader.majorVersion()).arg(reqHeader.minorVersion()).toLatin1();
            _accessLogger.setTimestamp(QDateTime::currentDateTime());
            _accessLogger.setRequest(firstLine);
            _accessLogger.setRemoteHost((ListenPort > 0) ? originatingClientAddress().toString().toLatin1() : QByteArrayLiteral("(unix)"));
            _accessLogger.startElapsedTimer();
        }

        tSystemDebug("method : {}", reqHeader.method().data());
        tSystemDebug("path : {}", reqHeader.path().data());

        // HTTP method
        Tf::HttpMethod method = _httpRequest->method();
        // A plus sign isn't a space in the path, unlike in the query
        const QByteArray encodedPath = reqHeader.path().mid(0, reqHeader.path().indexOf('?'));
        QString path = QString::fromUtf8(QByteArray::fromPercentEncoding(encodedPath));

        if (LimitRequestBodyBytes > 0 && reqHeader.contentLength() > (uint)LimitRequestBodyBytes) {
            tSystemWarn("Content-Length: {}  LimitRequestBodyBytes:{}", reqHeader.contentLength(), LimitRequestBodyBytes);
            throw ClientErrorException((int)Tf::StatusCode::RequestEntityTooLarge, __FILE__, __LINE__);  // Request Entity Too Large
        }

        // The content of QUERY is defined by its media type, so it's required (RFC 10008, section 2)
        if (_httpRequest->realMethod() == Tf::HttpMethod::Query && reqHeader.contentType().trimmed().isEmpty()) [[unlikely]] {
            Tf::warn("QUERY request without Content-Type  path:{}", path);
            throw ClientErrorException((int)Tf::StatusCode::BadRequest, __FILE__, __LINE__);
        }

        // Routing info exists?
        // Splits the path before decoding, because '%2F' isn't a delimiter (RFC 3986, section 2.4)
        QStringList components = TUrlRoute::splitPath(QString::fromLatin1(encodedPath));
        for (auto &component : components) {
            component = QString::fromUtf8(QByteArray::fromPercentEncoding(component.toLatin1()));
        }
        TRouting route = TUrlRoute::instance().findRouting(method, components);

        tSystemDebug("Routing: controller:{}  action:{}", (const char*)route.controller.data(),
            (const char*)route.action.data());

        if (!route.exists) {
            // Default URL routing

            if (directViewRenderMode()) {  // Direct view render mode?
                // Direct view setting
                route.setRouting(QByteArrayLiteral("directcontroller"), QByteArrayLiteral("show"), components);
            } else {
                QByteArray c = components.value(0).toLatin1().toLower();
                if (!c.isEmpty()) {
                    if (!TActionController::disabledControllers().contains(c)) [[likely]] {  // Can not call 'ApplicationController'
                        // Default action: "index"
                        QByteArray action = components.value(1, QStringLiteral("index")).toLatin1();
                        route.setRouting(c + QByteArrayLiteral("controller"), action, components.mid(2));
                    }
                }
                tSystemDebug("Active Controller : {}", (const char*)route.controller.data());
            }
        }

        // Call controller method
        TDispatcher<TActionController> ctlrDispatcher(route.controller);
        _currController = ctlrDispatcher.object();

        QByteArray allowedMethods;  // Not empty if only the method differs from the routes
        if (!route.exists) {
            allowedMethods = TUrlRoute::instance().allowedMethods(components);
            if (!allowedMethods.isEmpty() && _currController) {
                if (ctlrDispatcher.hasMethod(route.action)) {
                    allowedMethods.clear();  // The default routing is available
                } else {
                    _currController = nullptr;
                }
            }
        }

        if (TCorsPolicy::instance().isPreflight(reqHeader)) [[unlikely]] {
            // Responds without calling the action. Browsers check the method of the actual request
            _currController = nullptr;
            QByteArray methods = route.exists ? TUrlRoute::instance().allowedMethods(components) : allowedMethods;
            if (methods.isEmpty()) {
                methods = QByteArrayLiteral("GET, HEAD, POST, PUT, PATCH, DELETE, QUERY");
            }
            TCorsPolicy::instance().setPreflightHeaders(reqHeader, methods, responseHeader);
            const int responseBytes = writeResponse(Tf::StatusCode::NoContent, responseHeader, QByteArray(), nullptr, 0);
            _accessLogger.setResponseBytes(responseBytes);
            _accessLogger.setStatusCode(responseHeader.statusCode());

        } else if (_currController) {
            _currController->setActionName(route.action);
            _currController->setArguments(route.params);
            _currController->setContext(this);

            // Session
            if (_currController->sessionEnabled()) {
                TSession session;
                QByteArray sessionId = _httpRequest->cookie(TSession::sessionName());
                if (!sessionId.isEmpty()) {
                    // Finds a session
                    session = TSessionManager::instance().findSession(sessionId);
                }
                _currController->setSession(session);

                // Exports flash-variant
                _currController->exportAllFlashVariants();
            }

            // Verify authenticity token
            if (EnableCsrfProtectionModuleFlag && _currController->csrfProtectionEnabled() && !_currController->exceptionActionsOfCsrfProtection().contains(route.action)) {
                // Checks both methods, because either of them can be the one that changes data:
                // a real POST, or a GET overridden by '_method=delete'
                if (isCsrfProtectedMethod(_httpRequest->realMethod()) || isCsrfProtectedMethod(method)) {
                    if (!_currController->verifyRequest(*_httpRequest)) {
                        throw SecurityException("Invalid authenticity token", __FILE__, __LINE__);
                    }
                }
            }

            if (_currController->sessionEnabled()) {
                if (SessionAutoIdRegeneration || _currController->session().id().isEmpty()) {
                    TSessionManager::instance().remove(_currController->session()._sessionId);  // Removes the old session
                    // Re-generate session ID
                    _currController->session()._sessionId = TSessionManager::instance().generateId();
                    tSystemDebug("Re-generate session ID: {}", (const char*)_currController->session()._sessionId.data());
                }

                // Sets CSRF protection information
                TActionController::setCsrfProtectionInto(_currController->session());
            }

            // Database Transaction
            for (int databaseId = 0; databaseId < Tf::app()->sqlDatabaseSettingsCount(); ++databaseId) {
                setTransactionEnabled(_currController->transactionEnabled(), databaseId);
            }

            // Do filters
            if (_currController->preFilter()) {
                // Dispatches
                bool inv = ctlrDispatcher.invoke(route.action, route.params);
                if (!inv) {
                    _currController->setStatusCode(Tf::StatusCode::NotFound);
                }
            }

            // Flushes response and sets access log
            flushResponse(_currController, false);
            responded = true;
            flushed = _immediateResponse;

            // Session
            if (_currController->sessionEnabled()) {
                // Session GC
                TSessionManager::instance().collectGarbage();

                // Commits a transaction for session
                commitTransactions();
            }

        } else {
            // If no controller
            int responseBytes = 0;

            if (route.controller.startsWith('/')) {
                path = route.controller;
            }

            if (method == Tf::HttpMethod::Options && !allowedMethods.isEmpty()) {
                responseHeader.setRawHeader(QByteArrayLiteral("Allow"), allowedMethods);
                responseBytes = writeResponse(Tf::StatusCode::NoContent, responseHeader, QByteArray(), nullptr, 0);

            } else if (method == Tf::HttpMethod::Get || method == Tf::HttpMethod::Head) {
                QString canonicalPath = QUrl(QStringLiteral(".")).resolved(QUrl(path)).toString().mid(1);
                QFile reqPath(Tf::app()->publicPath() + canonicalPath);
                QFileInfo fi(reqPath);
                tSystemDebug("canonicalPath : {}", canonicalPath);

                if (fi.isFile() && fi.isReadable()) {
                    // Gets it in UTC, because the conversion to local time takes a lock shared by all threads
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
                    const QDateTime lastModified = fi.lastModified(QTimeZone::UTC);
#else
                    const QDateTime lastModified = fi.lastModified();
#endif
                    // Check "If-Modified-Since" header for caching
                    bool sendfile = true;
                    QByteArray ifModifiedSince = reqHeader.rawHeader(QByteArrayLiteral("If-Modified-Since"));

                    if (!ifModifiedSince.isEmpty()) {
                        QDateTime dt = THttpUtility::fromHttpDateTimeString(ifModifiedSince);
                        if (dt.isValid()) {
                            sendfile = (dt.toMSecsSinceEpoch() / 1000 != lastModified.toMSecsSinceEpoch() / 1000);
                        }
                    }

                    if (sendfile) {
                        // Sends a request file
                        responseHeader.setRawHeader(QByteArrayLiteral("Last-Modified"), THttpUtility::toHttpDateTimeUTCString(lastModified));
                        QByteArray type = Tf::app()->internetMediaType(fi.suffix());
                        responseBytes = writeResponse(Tf::StatusCode::OK, responseHeader, type, &reqPath, reqPath.size());
                    } else {
                        // Not send the data
                        responseBytes = writeResponse(Tf::StatusCode::NotModified, responseHeader);
                    }
                } else {
                    if (!allowedMethods.isEmpty()) {
                        responseHeader.setRawHeader(QByteArrayLiteral("Allow"), allowedMethods);
                        responseBytes = writeResponse(Tf::StatusCode::MethodNotAllowed, responseHeader);
                    } else if (!route.exists) {
                        responseBytes = writeResponse(Tf::StatusCode::NotFound, responseHeader);
                    } else {
                        // Routing not empty, redirect.
                        responseHeader.setRawHeader(QByteArrayLiteral("Location"), QUrl(path).toEncoded());
                        responseHeader.setContentType(QByteArrayLiteral("text/html"));
                        responseBytes = writeResponse(Tf::StatusCode::Found, responseHeader);
                    }
                }

            } else if (!allowedMethods.isEmpty()) {
                responseHeader.setRawHeader(QByteArrayLiteral("Allow"), allowedMethods);
                responseBytes = writeResponse(Tf::StatusCode::MethodNotAllowed, responseHeader);
            } else {
                responseBytes = writeResponse(Tf::StatusCode::BadRequest, responseHeader);
            }

            _accessLogger.setResponseBytes(responseBytes);
            _accessLogger.setStatusCode(responseHeader.statusCode());
        }

    } catch (ClientErrorException &e) {
        Tf::warn("Caught {}: status code:{}", e.className(), e.statusCode());
        tSystemWarn("Caught {}: status code:{}", e.className(), e.statusCode());
        responseError(e.statusCode());
    } catch (SecurityException &e) {
        Tf::warn("Caught {}: {}  [{}:{}]", e.className(), e.message(), e.fileName(), e.lineNumber());
        tSystemWarn("Caught {}: {}  [{}:{}]", e.className(), e.message(), e.fileName(), e.lineNumber());
        responseError(Tf::StatusCode::Forbidden);
    } catch (TfException &e) {
        Tf::error("Caught {}: {}  [{}:{}]", e.className(), e.message(), e.fileName(), e.lineNumber());
        tSystemError("Caught {}: {}  [{}:{}]", e.className(), e.message(), e.fileName(), e.lineNumber());
        responseError(Tf::StatusCode::InternalServerError);
    } catch (std::exception &e) {
        Tf::error("Caught Exception: {}", e.what());
        tSystemError("Caught Exception: {}", e.what());
        responseError(Tf::StatusCode::InternalServerError);
    } catch (...) {
        // Otherwise the process would be terminated
        Tf::error("Caught an exception of unknown type");
        tSystemError("Caught an exception of unknown type");
        responseError(Tf::StatusCode::InternalServerError);
    }

    if (!flushed) {
        _accessLogger.write();  // Writes access log
    }
    _currController = nullptr;
    _httpRequest = nullptr;  // The caller may respond with an error after deleting the request
}


void TActionContext::release()
{
    TDatabaseContext::release();

    for (auto temp : (const QList<TTemporaryFile *> &)_tempFiles) {
        delete temp;
    }
    _tempFiles.clear();

    for (auto &file : (const QStringList &)_autoRemoveFiles) {
        QFile(file).remove();
    }
    _autoRemoveFiles.clear();
}


void TActionContext::flushResponse(TActionController *controller, bool immediate)
{
    static const QString SessionCookiePath = Tf::appSettings()->value(Tf::SessionCookiePath).toString().trimmed();
    static const QString SessionCookieDomain = Tf::appSettings()->value(Tf::SessionCookieDomain).toString().trimmed();
    static const QByteArray SessionCookieSameSite = Tf::appSettings()->value(Tf::SessionCookieSameSite).toByteArray().trimmed();
    static const int SessionCookieMaxAge = ([]() -> int {
        QString maxagestr = Tf::appSettings()->value(Tf::SessionCookieMaxAge).toString().trimmed();
        return maxagestr.toInt();
    }());

    if (!controller) {
        return;
    }

    _autoRemoveFiles << controller->_autoRemoveFiles;  // Adds auto-remove files

    // Post filter
    controller->postFilter();

    if (controller->rollbackRequested()) {
        rollbackTransactions();
    } else {
        // Commits a transaction to the database
        commitTransactions();
    }

    // Session store
    if (controller->sessionEnabled()) {
        bool stored = TSessionManager::instance().store(controller->session());
        if (stored) [[likely]] {
            controller->addCookie(TSession::sessionName(), controller->session().id(), SessionCookieMaxAge,
                SessionCookiePath, SessionCookieDomain, false, true, SessionCookieSameSite);

            // Commits a transaction for session
            commitTransactions();

        } else {
            tSystemError("Failed to store a session");
        }
    }

    // KVS pool
    releaseKvsDatabases();

    // WebSocket tasks
    if (!controller->_taskList.isEmpty()) {
        QVariantList lst;
        for (auto &task : (const QList<QPair<int, QVariant>> &)controller->_taskList) {
            const QVariant &taskData = task.second;

            switch (task.first) {
            case TActionController::SendCloseTo: {
                lst = taskData.toList();
                TAbstractWebSocket *websocket = TAbstractWebSocket::searchWebSocket(lst[0].toInt());
                if (websocket) {
                    websocket->sendClose(lst[1].toInt());
                }
            } break;

            case TActionController::PublishText: {
                lst = taskData.toList();
                QString topic = lst[0].toString();
                QString text = lst[1].toString();
                TPublisher::instance()->publish(topic, text, nullptr);
            } break;

            case TActionController::PublishBinary: {
                lst = taskData.toList();
                QString topic = lst[0].toString();
                QByteArray binary = lst[1].toByteArray();
                TPublisher::instance()->publish(topic, binary, nullptr);
            } break;

            default:
                tSystemError("Invalid logic  [{}:{}]", __FILE__, __LINE__);
                break;
            }
        }
        controller->_taskList.clear();
    }

    if (_immediateResponse) {
        return;  // Has been sent already, with the access log
    }
    _immediateResponse = immediate;

    // Sets charset to the content-type
    QByteArray ctype = controller->_response.header().contentType().toLower();
    if (ctype.startsWith("text") && !ctype.contains("charset")) {
        ctype += "; charset=";
        ctype += QStringConverter::nameForEncoding(Tf::app()->encodingForHttpOutput());
        controller->_response.header().setContentType(ctype);
    }

    // Sets the default status code of HTTP response
    int responseBytes = 0;
    if (controller->_response.isBodyNull()) [[unlikely]] {
        THttpResponseHeader header;
        responseBytes = writeResponse(Tf::StatusCode::NotFound, header);
        _accessLogger.setStatusCode(header.statusCode());

    } else {
        controller->_response.header().setStatusLine(controller->statusCode(), THttpUtility::getResponseReasonPhrase(controller->statusCode()));

        // Writes a response and access log
        int64_t bodyLength = (controller->_response.header().contentLength() > 0) ? controller->_response.header().contentLength() : controller->response().bodyLength();
        responseBytes = writeResponse(controller->_response.header(), controller->_response.bodyIODevice(), bodyLength);
        _accessLogger.setStatusCode(controller->statusCode());
    }
    _accessLogger.setResponseBytes(responseBytes);

    if (immediate) {
        flushSocket();
        _accessLogger.write();  // Writes access log
        closeSocket();
    }
}


/*!
  Writes a response of the \a statusCode with a body generated by the framework.
  If it's an error, the body is in JSON or HTML according to the Accept header of
  the request. It's always in HTML if the request couldn't be read.
*/
int64_t TActionContext::writeResponse(Tf::StatusCode statusCode, THttpResponseHeader &header)
{
    QByteArray body;

    if (statusCode == Tf::StatusCode::NotModified) {
        return writeResponse(statusCode, header, QByteArray(), nullptr, 0);
    }
    if ((int)statusCode >= 400) {
        if (_httpRequest) {
            body = createJsonError(statusCode, _httpRequest->header(), header);
            if (!body.isEmpty()) {
                QBuffer buf(&body);
                return writeResponse(statusCode, header, QByteArray(), &buf, body.length());
            }
        }

        QFile html(Tf::app()->publicPath() + QString::number((int)statusCode) + QLatin1String(".html"));
        if (html.exists() && html.open(QIODevice::ReadOnly)) {
            body = html.readAll();
            html.close();
        }
    }
    if (body.isEmpty()) {
        body.reserve(1024);
        body += "<html><body>";
        body += THttpUtility::getResponseReasonPhrase(statusCode);
        body += " (";
        body += QByteArray::number((int)statusCode);
        body += ")</body></html>";
    }

    QBuffer buf(&body);
    return writeResponse(statusCode, header, QByteArrayLiteral("text/html"), &buf, body.length());
}


int64_t TActionContext::writeResponse(Tf::StatusCode statusCode, THttpResponseHeader &header, const QByteArray &contentType, QIODevice *body, int64_t length)
{

    header.setStatusLine(statusCode, THttpUtility::getResponseReasonPhrase(statusCode));
    if (!contentType.isEmpty()) {
        header.setContentType(contentType);
    }

    return writeResponse(header, body, length);
}


int64_t TActionContext::writeResponse(THttpResponseHeader &header, QIODevice *body, int64_t length)
{
    if (header.statusCode() == Tf::StatusCode::NoContent) {
        // Has neither the body nor Content-Length
        header.removeAllRawHeaders(QByteArrayLiteral("Content-Length"));
        body = nullptr;
    } else {
        header.setContentLength(length);
        tSystemDebug("content-length: {}", (qint64)header.contentLength());
    }

    if (_httpRequest) {
        TCorsPolicy::instance().setHeaders(_httpRequest->header(), header);
    }

    // The response to HEAD has the same header as the one to GET. Checks the method in the
    // request line because the client doesn't read the body even if the method is overridden
    if (_httpRequest && _httpRequest->realMethod() == Tf::HttpMethod::Head) {
        body = nullptr;
    }

    header.setRawHeader(QByteArrayLiteral("Server"), QByteArrayLiteral("TreeFrog server"));
    header.setCurrentDate();

    // Write data
    return writeResponse(header, body);
}


void TActionContext::emitError(int)
{
}


TTemporaryFile &TActionContext::createTemporaryFile()
{
    TTemporaryFile *file = new TTemporaryFile();
    _tempFiles << file;
    return *file;
}


QHostAddress TActionContext::clientAddress() const
{
    return _httpRequest->clientAddress();
}


QHostAddress TActionContext::originatingClientAddress() const
{
    return _httpRequest->originatingClientAddress();
}

/*!
  Returns the keep-alive timeout in seconds.
 */
int TActionContext::keepAliveTimeout()
{
    static int keepAliveTimeout = []() {
        int timeout = Tf::appSettings()->value(Tf::HttpKeepAliveTimeout).toInt();
        return std::max(timeout, 0);
    }();
    return keepAliveTimeout;
}

/*!
  Returns true if the client requests to keep the connection after the
  response.
*/
bool TActionContext::isKeepAliveRequested(const THttpRequestHeader &header)
{
    const QByteArray connection = header.rawHeader(QByteArrayLiteral("Connection")).toLower();
    if (header.majorVersion() < 1 || (header.majorVersion() == 1 && header.minorVersion() == 0)) {
        return connection.contains("keep-alive");
    }
    return !connection.contains("close");
}

/*!
  Creates the body of an error of the \a statusCode in the media type
  application/problem+json (RFC 9457), and sets Content-Type and Vary of the
  \a responseHeader. Returns an empty byte array if the Accept header of the
  request doesn't ask for JSON; the caller must respond in HTML.
*/
QByteArray TActionContext::createJsonError(Tf::StatusCode statusCode, const THttpRequestHeader &requestHeader, THttpResponseHeader &responseHeader)
{
    responseHeader.addRawHeader(QByteArrayLiteral("Vary"), QByteArrayLiteral("Accept"));  // Even if it's in HTML
    if (!isJsonRequested(requestHeader)) {
        return QByteArray();
    }

    responseHeader.setContentType(QByteArrayLiteral("application/problem+json"));
    const QJsonObject problem {
        {QStringLiteral("type"), QStringLiteral("about:blank")},
        {QStringLiteral("title"), QString::fromLatin1(THttpUtility::getResponseReasonPhrase(statusCode))},
        {QStringLiteral("status"), (int)statusCode},
    };
    return QJsonDocument(problem).toJson(QJsonDocument::Compact);
}


TActionContext *TActionContext::currentActionContext()
{
    return actionContextPtrTls;
}


void TActionContext::setCurrentActionContext(TActionContext *context)
{
    if (context && actionContextPtrTls) {
        tSystemWarn("Duplicate set : setCurrentActionContext()");
    }
    actionContextPtrTls = context;
}

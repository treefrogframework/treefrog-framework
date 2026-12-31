/* Copyright (c) 2026, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tcorspolicy.h"
#include "tsystemglobal.h"
#include <QRegularExpression>
#include <TAppSettings>
#include <THttpRequestHeader>
#include <THttpResponseHeader>

/*!
  \class TCorsPolicy
  \brief The TCorsPolicy class adds the headers of the CORS protocol, defined in
  the Fetch Standard, to the responses according to the settings 'Cors.*' in the
  application.ini.

  It only tells browsers which origins may read the responses. The requests from
  the other origins aren't refused, so it's not an access control. If no origin is
  allowed, which is the default, it does nothing.
*/

namespace {

// Splits the values delimited by commas. QSettings has split them already unless they are quoted
QStringList splitValues(const QStringList &values)
{
    QStringList list;
    for (const auto &value : values.join(QLatin1Char(',')).split(QLatin1Char(','))) {
        const QString str = value.trimmed();
        if (!str.isEmpty()) {
            list << str;
        }
    }
    return list;
}

}

/*!
  Constructor. If the \a allowedOrigins contains "*", all origins are allowed; in
  this case \a allowCredentials is ignored with an error message, because the
  specification doesn't allow the combination.
*/
TCorsPolicy::TCorsPolicy(const QStringList &allowedOrigins, const QStringList &allowedHeaders, const QStringList &exposedHeaders, bool allowCredentials, int maxAge) :
    _allowedHeaders(splitValues(allowedHeaders).join(QLatin1String(", ")).toLatin1()),
    _exposedHeaders(splitValues(exposedHeaders).join(QLatin1String(", ")).toLatin1()),
    _allowCredentials(allowCredentials),
    _maxAge(maxAge)
{
    static const QRegularExpression OriginFormat(QStringLiteral("^[a-z][a-z0-9+.-]*://[^/?#@*\\s]+$"));

    for (const auto &value : splitValues(allowedOrigins)) {
        const QString origin = value.toLower();
        if (origin == QLatin1String("*")) {
            _anyOrigin = true;
        } else if (OriginFormat.match(origin).hasMatch()) {
            _allowedOrigins << origin.toLatin1();
        } else {
            Tf::error("Invalid origin in Cors.AllowedOrigins: {}", value);
            tSystemError("Invalid origin in Cors.AllowedOrigins: {}", value);
        }
    }

    if (_anyOrigin && _allowCredentials) {
        Tf::error("Cors.AllowCredentials is ignored because Cors.AllowedOrigins is '*'");
        tSystemError("Cors.AllowCredentials is ignored because Cors.AllowedOrigins is '*'");
        _allowCredentials = false;
    }
}

/*!
  Returns true if CORS is enabled and the \a request is a CORS-preflight request,
  which browsers send before the actual request. It must not be passed to the
  action.
*/
bool TCorsPolicy::isPreflight(const THttpRequestHeader &request) const
{
    return isEnabled() && request.method() == "OPTIONS"
        && request.hasRawHeader(QByteArrayLiteral("Origin"))
        && request.hasRawHeader(QByteArrayLiteral("Access-Control-Request-Method"));
}

/*!
  Sets the headers specific to the response to a CORS-preflight \a request.
  Nothing is set if the origin isn't allowed, which makes the browser give up the
  actual request. setHeaders() is needed too.
*/
void TCorsPolicy::setPreflightHeaders(const THttpRequestHeader &request, const QByteArray &allowedMethods, THttpResponseHeader &response) const
{
    if (!isAllowedOrigin(request.rawHeader(QByteArrayLiteral("Origin")))) {
        return;
    }

    response.setRawHeader(QByteArrayLiteral("Access-Control-Allow-Methods"), allowedMethods);
    if (!_allowedHeaders.isEmpty()) {
        response.setRawHeader(QByteArrayLiteral("Access-Control-Allow-Headers"), _allowedHeaders);
    }
    if (_maxAge >= 0) {
        response.setRawHeader(QByteArrayLiteral("Access-Control-Max-Age"), QByteArray::number(_maxAge));
    }
}

/*!
  Sets the headers common to all the responses. If the action has set
  Access-Control-Allow-Origin by itself, it isn't changed.
*/
void TCorsPolicy::setHeaders(const THttpRequestHeader &request, THttpResponseHeader &response) const
{
    if (!isEnabled()) [[likely]] {
        return;
    }

    if (!_anyOrigin) {
        // The response depends on the origin, even if there is no header of CORS
        response.addRawHeader(QByteArrayLiteral("Vary"), QByteArrayLiteral("Origin"));
    }

    const QByteArray origin = request.rawHeader(QByteArrayLiteral("Origin"));
    if (!isAllowedOrigin(origin) || response.hasRawHeader(QByteArrayLiteral("Access-Control-Allow-Origin"))) {
        return;
    }

    response.setRawHeader(QByteArrayLiteral("Access-Control-Allow-Origin"), _anyOrigin ? QByteArrayLiteral("*") : origin);
    if (_allowCredentials) {
        response.setRawHeader(QByteArrayLiteral("Access-Control-Allow-Credentials"), QByteArrayLiteral("true"));
    }
    if (!_exposedHeaders.isEmpty() && !isPreflight(request)) {
        response.setRawHeader(QByteArrayLiteral("Access-Control-Expose-Headers"), _exposedHeaders);
    }
}

// The value is compared as a whole. If all origins are allowed, returns true even without Origin,
// because the response may be cached and used for a request from another origin
bool TCorsPolicy::isAllowedOrigin(const QByteArray &origin) const
{
    return _anyOrigin || (!origin.isEmpty() && _allowedOrigins.contains(origin.toLower()));
}

/*!
  Returns the policy of the application.ini. It's called when the server starts, so
  that wrong settings are logged at that time.
*/
const TCorsPolicy &TCorsPolicy::instance()
{
    static const TCorsPolicy policy {
        Tf::appSettings()->value(Tf::CorsAllowedOrigins).toStringList(),
        Tf::appSettings()->value(Tf::CorsAllowedHeaders).toStringList(),
        Tf::appSettings()->value(Tf::CorsExposedHeaders).toStringList(),
        Tf::appSettings()->value(Tf::CorsAllowCredentials).toBool(),
        Tf::appSettings()->value(Tf::CorsMaxAge).toInt(),
    };
    return policy;
}

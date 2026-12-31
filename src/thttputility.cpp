/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "thttputility.h"
#include "tsystemglobal.h"
#include <QLocale>
#include <QMap>
#include <QUrl>
#include <QStringEncoder>
#include <THttpRequestHeader>
#include <algorithm>
#include <cstdlib>
#include <format>
#include <string>

#if defined(Q_OS_WIN)
#include <qt_windows.h>
#endif
#include <ctime>

constexpr auto HTTP_DATE_TIME_FORMAT = "ddd, d MMM yyyy hh:mm:ss";

const QMap<int, QByteArray> reasonPhrase = {
    // Informational 1xx
    {(int)Tf::StatusCode::Continue, "Continue"},
    {(int)Tf::StatusCode::SwitchingProtocols, "Switching Protocols"},
    // Successful 2xx
    {(int)Tf::StatusCode::OK, "OK"},
    {(int)Tf::StatusCode::Created, "Created"},
    {(int)Tf::StatusCode::Accepted, "Accepted"},
    {(int)Tf::StatusCode::NonAuthoritativeInformation, "Non-Authoritative Information"},
    {(int)Tf::StatusCode::NoContent, "No Content"},
    {(int)Tf::StatusCode::ResetContent, "Reset Content"},
    {(int)Tf::StatusCode::PartialContent, "Partial Content"},
    // Redirection 3xx
    {(int)Tf::StatusCode::MultipleChoices, "Multiple Choices"},
    {(int)Tf::StatusCode::MovedPermanently, "Moved Permanently"},
    {(int)Tf::StatusCode::Found, "Found"},
    {(int)Tf::StatusCode::SeeOther, "See Other"},
    {(int)Tf::StatusCode::NotModified, "Not Modified"},
    {(int)Tf::StatusCode::UseProxy, "Use Proxy"},
    {(int)Tf::StatusCode::TemporaryRedirect, "Temporary Redirect"},
    // Client Error 4xx
    {(int)Tf::StatusCode::BadRequest, "Bad Request"},
    {(int)Tf::StatusCode::Unauthorized, "Unauthorized"},
    {(int)Tf::StatusCode::PaymentRequired, "Payment Required"},
    {(int)Tf::StatusCode::Forbidden, "Forbidden"},
    {(int)Tf::StatusCode::NotFound, "Not Found"},
    {(int)Tf::StatusCode::MethodNotAllowed, "Method Not Allowed"},
    {(int)Tf::StatusCode::NotAcceptable, "Not Acceptable"},
    {(int)Tf::StatusCode::ProxyAuthenticationRequired, "Proxy Authentication Required"},
    {(int)Tf::StatusCode::RequestTimeout, "Request Timeout"},
    {(int)Tf::StatusCode::Conflict, "Conflict"},
    {(int)Tf::StatusCode::Gone, "Gone"},
    {(int)Tf::StatusCode::LengthRequired, "Length Required"},
    {(int)Tf::StatusCode::PreconditionFailed, "Precondition Failed"},
    {(int)Tf::StatusCode::RequestEntityTooLarge, "Request Entity Too Large"},
    {(int)Tf::StatusCode::RequestURITooLong, "Request-URI Too Long"},
    {(int)Tf::StatusCode::UnsupportedMediaType, "Unsupported Media Type"},
    {(int)Tf::StatusCode::RequestedRangeNotSatisfiable, "Requested Range Not Satisfiable"},
    {(int)Tf::StatusCode::ExpectationFailed, "Expectation Failed"},
    {(int)Tf::StatusCode::MisdirectedRequest, "Misdirected Request"},
    {(int)Tf::StatusCode::UnprocessableContent, "Unprocessable Content"},
    {(int)Tf::StatusCode::Locked, "Locked"},
    {(int)Tf::StatusCode::FailedDependency, "Failed Dependency"},
    {(int)Tf::StatusCode::TooEarly, "Too Early"},
    {(int)Tf::StatusCode::UpgradeRequired, "Upgrade Required"},
    {(int)Tf::StatusCode::PreconditionRequired, "Precondition Required"},
    {(int)Tf::StatusCode::TooManyRequests, "Too Many Requests"},
    {(int)Tf::StatusCode::RequestHeaderFieldsTooLarge, "Request Header Fields Too Large"},
    {(int)Tf::StatusCode::UnavailableForLegalReasons, "Unavailable For Legal Reasons"},
    // Server Error 5xx
    {(int)Tf::StatusCode::InternalServerError, "Internal Server Error"},
    {(int)Tf::StatusCode::NotImplemented, "Not Implemented"},
    {(int)Tf::StatusCode::BadGateway, "Bad Gateway"},
    {(int)Tf::StatusCode::ServiceUnavailable, "Service Unavailable"},
    {(int)Tf::StatusCode::GatewayTimeout, "Gateway Timeout"},
    {(int)Tf::StatusCode::HTTPVersionNotSupported, "HTTP Version Not Supported"},
};


/*!
  \class THttpUtility
  \brief The THttpUtility class contains static utility functions for HTTP, such
  as escaping, URL encoding and conversion of date and time.
*/

/*!
  Decodes the URL-encoded string \a enc of UTF-8. A plus sign is decoded to a
  space.
  \note For the names and values of queries and forms, not for URL paths, in which
  a plus sign is a literal one.
  \sa toUrlEncoding()
*/
QString THttpUtility::fromUrlEncoding(const QByteArray &enc)
{
    QByteArray d = enc;
    d = QByteArray::fromPercentEncoding(d.replace("+", "%20"));
    return QString::fromUtf8(d.constData(), d.length());
}

/*!
  Encodes the string \a input to a URL-encoded string of UTF-8. A space is encoded
  to a plus sign. ASCII letters, digits and the characters of \a exclude are not
  encoded.
  \sa fromUrlEncoding()
*/
QByteArray THttpUtility::toUrlEncoding(const QString &input, const QByteArray &exclude)
{
    return input.toUtf8().toPercentEncoding(exclude, "~").replace("%20", "+");
}


/*!
  Parses \a enc of the format application/x-www-form-urlencoded, such as
  "a=1&b=2", and returns the list of the pairs of the decoded name and value. The
  value can contain '=' that isn't encoded.
*/
QList<QPair<QString, QString>> THttpUtility::fromFormUrlEncoded(const QByteArray &enc)
{
    QList<QPair<QString, QString>> items;

    if (!enc.isEmpty()) {
        const QByteArrayList formdata = enc.split('&');
        for (auto &f : formdata) {
            // Only the first '=' is the delimiter
            const auto idx = f.indexOf('=');
            const QByteArray name = (idx < 0) ? f : f.left(idx);
            const QByteArray value = (idx < 0) ? QByteArray() : f.mid(idx + 1);
            if (!name.isEmpty()) {
                QString key = THttpUtility::fromUrlEncoding(name);
                QString val = THttpUtility::fromUrlEncoding(value);
                items << QPair<QString, QString>(key, val);
            }
        }
    }
    return items;
}

/*!
  Returns a converted copy of \a input. All applicable characters in \a input
  are converted to HTML entities. The conversions performed are:
  - & (ampersand) becomes &amp;amp;.
  - " (double quote) becomes &amp;quot; when Tf::Compatible or Tf::Quotes
    is set.
  - ' (single quote) becomes &amp;#039; only when Tf::Quotes is set.
  - < (less than) becomes &amp;lt;.
  - > (greater than) becomes &amp;gt;.
*/
QString THttpUtility::htmlEscape(const QString &input, Tf::EscapeFlag flag)
{
    const QLatin1Char amp('&');
    const QLatin1Char lt('<');
    const QLatin1Char gt('>');
    const QLatin1Char dquot('"');
    const QLatin1Char squot('\'');
    const QLatin1String eamp("&amp;");
    const QLatin1String elt("&lt;");
    const QLatin1String egt("&gt;");
    const QString edquot("&quot;");
    const QString esquot("&#039;");

    QString escaped;
    escaped.reserve(int(input.length() * 1.1));
    for (int i = 0; i < input.length(); ++i) {
        if (input.at(i) == amp) {
            escaped += eamp;
        } else if (input.at(i) == lt) {
            escaped += elt;
        } else if (input.at(i) == gt) {
            escaped += egt;
        } else if (input.at(i) == dquot) {
            escaped += (flag == Tf::Compatible || flag == Tf::Quotes) ? edquot : input.at(i);
        } else if (input.at(i) == squot) {
            escaped += (flag == Tf::Quotes) ? esquot : input.at(i);
        } else {
            escaped += input.at(i);
        }
    }
    return escaped;
}

/*!
  This function overloads htmlEscape(const QString &, Tf::EscapeFlag).
*/
QString THttpUtility::htmlEscape(const char *input, Tf::EscapeFlag flag)
{
    return htmlEscape(QString(input), flag);
}

/*!
  This function overloads htmlEscape(const QString &, Tf::EscapeFlag).
*/
QString THttpUtility::htmlEscape(const QByteArray &input, Tf::EscapeFlag flag)
{
    return htmlEscape(QString(input), flag);
}

/*!
  This function overloads htmlEscape(const QString &, Tf::EscapeFlag).
*/
QString THttpUtility::htmlEscape(const QVariant &input, Tf::EscapeFlag flag)
{
    if (input.userType() == QMetaType::QUrl) {
        return htmlEscape(input.toUrl().toString(QUrl::FullyEncoded), flag);
    } else {
        return htmlEscape(input.toString(), flag);
    }
}

/*!
  Returns a converted copy of \a input. All applicable characters in \a input
  are converted to JSON representation. The conversions
  performed are:
  - & (ampersand) becomes \\u0026.
  - < (less than) becomes \\u003C.
  - > (greater than) becomes \\u003E.
*/
QString THttpUtility::jsonEscape(const QString &input)
{
    const QLatin1Char amp('&');
    const QLatin1Char lt('<');
    const QLatin1Char gt('>');

    QString escaped;
    escaped.reserve(int(input.length() * 1.1));
    for (int i = 0; i < input.length(); ++i) {
        if (input.at(i) == amp) {
            escaped += QLatin1String("\\u0026");
        } else if (input.at(i) == lt) {
            escaped += QLatin1String("\\u003C");
        } else if (input.at(i) == gt) {
            escaped += QLatin1String("\\u003E");
        } else {
            escaped += input.at(i);
        }
    }
    return escaped;
}

/*!
  This function overloads jsonEscape(const QString &).
*/
QString THttpUtility::jsonEscape(const char *input)
{
    return jsonEscape(QString(input));
}

/*!
  This function overloads jsonEscape(const QString &).
*/
QString THttpUtility::jsonEscape(const QByteArray &input)
{
    return jsonEscape(QString(input));
}

/*!
  This function overloads jsonEscape(const QString &).
*/
QString THttpUtility::jsonEscape(const QVariant &input)
{
    return jsonEscape(input.toString());
}

/*!
  Encodes the string \a input to an encoded-word of MIME, such as
  "=?UTF-8?B?...?=", which is used in headers of e-mails. The \a encoding is the
  name of the character set; if it is unknown, UTF-8 is used.
  \sa fromMimeEncoded()
*/
QByteArray THttpUtility::toMimeEncoded(const QString &input, const QByteArray &encoding)
{
    auto e = QStringConverter::encodingForName(encoding.data());
    QStringConverter::Encoding enc = (e) ? e.value() : QStringConverter::Utf8;
    return toMimeEncoded(input, enc);
}

/*!
  This is an overloaded function.
  \sa fromMimeEncoded()
*/
QByteArray THttpUtility::toMimeEncoded(const QString &input, QStringConverter::Encoding encoding)
{
    QByteArray encoded;
    QStringEncoder encoder(encoding);

    if (!encoder.isValid()) {
        return encoded;
    }

    QByteArray array = encoder.encode(input);
    encoded += "=?";
    encoded += encoder.name();
    encoded += "?B?";
    encoded += array.toBase64();
    encoded += "?=";
    return encoded;
}


/*!
  Decodes the encoded-word \a mime of MIME. Only the B (Base64) encoding is
  supported; an empty string is returned for the others.
  \sa toMimeEncoded()
*/
QString THttpUtility::fromMimeEncoded(const QByteArray &mime)
{
    QString text;

    if (!mime.startsWith("=?"))
        return text;

    int i = 2;
    int j = mime.indexOf('?', i);
    if (j > i) {
        QByteArray encoding = mime.mid(i, j - i);
        auto enc = QStringConverter::encodingForName(encoding);
        if (!enc) {
            return text;
        }
        QStringDecoder decoder(enc.value());

        i = ++j;
        int j = mime.indexOf('?', i);
        if (j > i) {
            QByteArray enc = mime.mid(i, j - i);
            i = ++j;
            j = mime.indexOf("?=", i);
            if (j > i) {
                if (enc == "B" || enc == "b") {
                    QByteArray base = mime.mid(i, i - j);
                    text = decoder.decode(QByteArray::fromBase64(base));
                } else if (enc == "Q" || enc == "q") {
                    // no implement..
                } else {
                    // bad parameter
                }
            }
        }
    }
    return text;
}

/*!
  Returns the reason phrase of the HTTP status code \a statusCode, such as
  "Not Found" for 404.
*/
QByteArray THttpUtility::getResponseReasonPhrase(Tf::StatusCode statusCode)
{
    return reasonPhrase.value((int)statusCode);
}

// Returns the offset from UTC, such as "+0900"
static QByteArray formatUtcOffset(int secs)
{
    const int mins = std::abs(secs) / 60;
    const std::string str = std::format("{}{:02}{:02}", (secs < 0 ? '-' : '+'), mins / 60, mins % 60);
    return QByteArray(str.data(), str.size());
}

/*!
  Returns the current numeric time zone of this computer, such as "+0900". It
  changes when daylight saving time begins or ends.
*/
QByteArray THttpUtility::timeZone()
{
    return formatUtcOffset(QDateTime::currentDateTime().offsetFromUtc());
}

// Formats in the IMF-fixdate of RFC 9110. Does not use strftime(), whose names depend on the locale.
static QByteArray formatHttpDateTime(std::time_t time)
{
    static const char *const DAY[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *const MONTH[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

    std::tm tm {};
#if defined(Q_OS_WIN)
    gmtime_s(&tm, &time);
#else
    gmtime_r(&time, &tm);
#endif
    const std::string str = std::format("{}, {:02} {} {:04} {:02}:{:02}:{:02} GMT", DAY[tm.tm_wday], tm.tm_mday,
        MONTH[tm.tm_mon], tm.tm_year + 1900, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return QByteArray(str.data(), str.size());
}

/*!
  Returns the string of the \a dateTime with its offset from UTC, such as
  "Mon, 1 Jan 2024 09:00:00 +0900". The offset is the one at the \a dateTime, so
  daylight saving time is taken into account. This is the format for e-mails; for
  the header fields of HTTP, use toHttpDateTimeUTCString().
*/
QByteArray THttpUtility::toHttpDateTimeString(const QDateTime &dateTime)
{
    QByteArray d = QLocale(QLocale::C).toString(dateTime, HTTP_DATE_TIME_FORMAT).toLatin1();
    d += ' ';
    d += formatUtcOffset(dateTime.offsetFromUtc());
    return d;
}

/*!
  Parses the HTTP datetime array given in \a dateTime, whose time zone is
  "GMT" or an offset such as "+0900", and returns the datetime as local time.
*/
QDateTime THttpUtility::fromHttpDateTimeString(const QByteArray &dateTime)
{
    // Parses the date and the time separately, because the time may not exist as local time (DST)
    const QByteArrayList parts = dateTime.trimmed().split(' ');
    if (parts.count() != 6) {
        return QDateTime();
    }
    const QByteArray &tz = parts[5];
    const QDate date = QLocale(QLocale::C).toDate(QString::fromLatin1(parts.mid(0, 4).join(' ')), "ddd, d MMM yyyy");
    const QTime time = QTime::fromString(QString::fromLatin1(parts[4]), "hh:mm:ss");
    if (!date.isValid() || !time.isValid()) {
        return QDateTime();
    }

    int64_t offset = 0;  // secs
    if (tz != "GMT") {
        bool ok = false;
        const int64_t hhmm = tz.mid(1).toInt(&ok);
        if (tz.length() != 5 || (tz[0] != '+' && tz[0] != '-') || !ok) {
            Tf::warn("Invalid time zone: {}", tz.data());
            return QDateTime();
        }
        offset = (hhmm / 100 * 60 + hhmm % 100) * 60 * (tz[0] == '-' ? -1 : 1);
    }

    const int64_t secs = QDate(1970, 1, 1).daysTo(date) * 86400 + time.msecsSinceStartOfDay() / 1000;
    return QDateTime::fromSecsSinceEpoch(secs - offset);
}

/*!
  Returns the string of the \a dateTime converted to GMT, such as
  "Mon, 01 Jan 2024 00:00:00 GMT", for the header fields of HTTP such as
  Last-Modified.
*/
QByteArray THttpUtility::toHttpDateTimeUTCString(const QDateTime &dateTime)
{
    return formatHttpDateTime(dateTime.toSecsSinceEpoch());
}

/*!
  Parses the date and time \a utc, which must end with "GMT" or "+0000". The
  returned object holds the date and time as written in \a utc, but its time
  specification is the local time. To get the correct time, use
  fromHttpDateTimeString().
*/
QDateTime THttpUtility::fromHttpDateTimeUTCString(const QByteArray &utc)
{
    if (!utc.endsWith(" +0000") && !utc.endsWith(" GMT")) {
        Tf::warn("HTTP Date-Time format error: {}", utc.data());
    }
    return QLocale(QLocale::C).toDateTime(utc.left(utc.lastIndexOf(' ')), HTTP_DATE_TIME_FORMAT);
}


/*!
  Returns the string of the current time in GMT for the header fields of HTTP,
  such as Date.
  \sa toHttpDateTimeUTCString()
*/
QByteArray THttpUtility::getUTCTimeString()
{
    // Formats once a second
    thread_local std::time_t lastTime = -1;
    thread_local QByteArray lastString;

    const std::time_t now = std::time(nullptr);
    if (now != lastTime) {
        lastString = formatHttpDateTime(now);
        lastTime = now;
    }
    return lastString;
}

/*!
  Validates the request line and the header fields about the message body of the
  \a header. Returns 0 if valid; otherwise returns the status code of the error.
  In this case the connection must be closed, because the end of the request is
  unknown and a part of the body could be handled as a next request (request
  smuggling). Internal use only.

  A request with Transfer-Encoding, such as chunked, is not supported.
*/
int THttpUtility::validateRequestHeader(const THttpRequestHeader &header)
{
    if (header.method().isEmpty() || header.path().isEmpty()) {
        return (int)Tf::StatusCode::BadRequest;
    }

    // A line without a colon is joined to the name of the next header, which would be
    // missed by the checks below
    const QByteArrayList names = header.rawHeaderList();
    for (const QByteArray &name : names) {
        if (name.isEmpty() || std::any_of(name.begin(), name.end(), [](char c) { return (uchar)c <= ' ' || c == 0x7f; })) {
            return (int)Tf::StatusCode::BadRequest;
        }
    }

    if (header.hasRawHeader(QByteArrayLiteral("Transfer-Encoding"))) {
        return (int)Tf::StatusCode::NotImplemented;
    }

    const QByteArrayList lengths = header.rawHeaders(QByteArrayLiteral("Content-Length"));
    if (!lengths.isEmpty()) {
        const QByteArray length = lengths.first().trimmed();
        bool valid = lengths.count() == 1 && !length.isEmpty()
            && std::all_of(length.begin(), length.end(), [](char c) { return c >= '0' && c <= '9'; });
        if (valid) {
            length.toLongLong(&valid);  // Checks overflow
        }
        if (!valid) {
            return (int)Tf::StatusCode::BadRequest;
        }
    }
    return 0;
}

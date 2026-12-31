/* Copyright (c) 2010-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tforwardedheader.h"
#include "tsystemglobal.h"
#include <QBuffer>
#include <QHostAddress>
#include <QJsonDocument>
#include <QRegularExpression>
#include <TAppSettings>
#include <THttpRequest>
#include <THttpUtility>
#include <TMultipartFormData>
#include <algorithm>


const QMap<QString, Tf::HttpMethod> methodHash = {
    {"get", Tf::HttpMethod::Get},
    {"head", Tf::HttpMethod::Head},
    {"post", Tf::HttpMethod::Post},
    {"options", Tf::HttpMethod::Options},
    {"put", Tf::HttpMethod::Put},
    {"delete", Tf::HttpMethod::Delete},
    {"trace", Tf::HttpMethod::Trace},
    {"connect", Tf::HttpMethod::Connect},
    {"patch", Tf::HttpMethod::Patch},
    {"query", Tf::HttpMethod::Query},
};


static bool httpMethodOverride()
{
    static bool method = Tf::appSettings()->value(Tf::EnableHttpMethodOverride).toBool();
    return (bool)method;
}


// Methods that don't change the state of the server
static bool isSafeMethod(Tf::HttpMethod method)
{
    return method == Tf::HttpMethod::Get || method == Tf::HttpMethod::Head || method == Tf::HttpMethod::Options || method == Tf::HttpMethod::Trace;
}


/*!
  \class THttpRequest
  \brief The THttpRequest class contains the information of an HTTP request.

  In an action, get the object by TActionController::request(). The items of the
  query string of the URL and the ones of the form are held separately.

  \code
  // GET /blog/index?page=2
  int page = request().queryItemValue("page", "1").toInt();

  // <input name="blog[title]"> <input name="blog[body]">
  QVariantMap blog = request().formItems("blog");   // {title, body}

  // <input name="tags[]"> <input name="tags[]">
  QStringList tags = request().formItemList("tags");

  // Content-Type: application/json
  QJsonObject json = request().jsonData().object();
  \endcode

  The body is parsed if the method is POST, PUT, PATCH or QUERY. The query string
  is parsed regardless of the method.
  The values are given by clients; validate them before using.
  \sa TActionController::request(), TFormValidator, TMultipartFormData
*/

/*!
  Constructor.
*/
THttpRequest::THttpRequest() :
    _d(std::make_unique<THttpRequestData>())
{}

/*!
  Constructor with the \a header and the \a body, which is parsed according to
  the content type.
*/
THttpRequest::THttpRequest(const THttpRequestHeader &header, const QByteArray &body, const QHostAddress &clientAddress, TActionContext *context) :
    _d(std::make_unique<THttpRequestData>())
{
    _d->header = header;
    _d->clientAddress = clientAddress;
    if (!body.isEmpty()) {
        bodyArray() = body;
    }
    parseBody(body, _d->header, context);
}

/*!
  Constructor with the \a header and the body that is read from the file
  \a filePath.
*/
THttpRequest::THttpRequest(const THttpRequestHeader &header, const QString &filePath, const QHostAddress &clientAddress, TActionContext *context) :
    _d(std::make_unique<THttpRequestData>())
{
    _d->header = header;
    _d->clientAddress = clientAddress;

    if (_d->header.contentType().trimmed().toLower().startsWith(QByteArrayLiteral("multipart/form-data"))) {
        parseBody(QByteArray(), _d->header, context);  // Only for the query string; the body is read from the file
        multipartFormData() = TMultipartFormData(filePath, boundary(), context);
        formItemList() = multipartFormData()._postParameters;
    } else {
        QFile file(filePath);
        if (file.open(QIODevice::ReadOnly)) {
            bodyArray() = file.readAll();
        }
        parseBody(bodyArray(), _d->header, context);
    }
}

/*!
  Returns the method of the HTTP request. If the option EnableHttpMethodOverride
  is true in application.ini, it can be overridden by the query parameter named
  '_method' or the header X-HTTP-Method-Override. GET, HEAD, OPTIONS and TRACE
  can't override the other methods, such as POST, because a request that changes
  data could otherwise pass for a safe one.
  \sa realMethod(), queryItemMethod(), getHttpMethodOverride()
*/
Tf::HttpMethod THttpRequest::method() const
{
    Tf::HttpMethod method = Tf::HttpMethod::Invalid;
    if (httpMethodOverride()) {
        method = queryItemMethod();  // query parameter named '_method'
        if (method == Tf::HttpMethod::Invalid) {
            method = getHttpMethodOverride();  // X-HTTP-* methods override
        }
    }

    const Tf::HttpMethod real = realMethod();
    if (method == Tf::HttpMethod::Invalid || (isSafeMethod(method) && !isSafeMethod(real))) {
        method = real;
    }
    return method;
}

/*!
  Returns the method written in the request line, which isn't overridden.
  \sa method()
*/
Tf::HttpMethod THttpRequest::realMethod() const
{
    QString s = _d->header.method().toLower();
    return methodHash.value(s, Tf::HttpMethod::Invalid);
}

/*!
  Returns the method specified by the header X-HTTP-Method-Override or
  X-METHOD-OVERRIDE. Returns Tf::Invalid if it isn't specified.
*/
Tf::HttpMethod THttpRequest::getHttpMethodOverride() const
{
    Tf::HttpMethod method;
    QString str = _d->header.rawHeader(QByteArrayLiteral("X-HTTP-Method-Override")).toLower();
    method = methodHash.value(str, Tf::HttpMethod::Invalid);
    if (method != Tf::HttpMethod::Invalid) {
        return method;
    }

    str = _d->header.rawHeader(QByteArrayLiteral("X-HTTP-Method")).toLower();
    if (method != Tf::HttpMethod::Invalid) {
        method = methodHash.value(str, Tf::HttpMethod::Invalid);
        return method;
    }

    str = _d->header.rawHeader(QByteArrayLiteral("X-METHOD-OVERRIDE")).toLower();
    method = methodHash.value(str, Tf::HttpMethod::Invalid);
    return method;
}

/*!
  Returns the method specified by the query parameter named '_method', in
  lowercase, such as "put" or "delete". Returns Tf::Invalid if it isn't specified.
*/
Tf::HttpMethod THttpRequest::queryItemMethod() const
{
    QString queryMethod = queryItemValue(QStringLiteral("_method"));
    return methodHash.value(queryMethod, Tf::HttpMethod::Invalid);
}


/*!
  Returns the value of the item \a name of the query string or the form data. If
  both have the item, the one of the form data is returned. If there is no such
  item, an empty string is returned.
  \sa queryItemValue(), formItemValue()
*/
QString THttpRequest::parameter(const QString &name) const
{
    return allParameters()[name].toString();
}


/*!
  Returns true if the \a items contain an item whose name is \a name,
  \a name[...] or \a name[...][...].
*/
bool THttpRequest::hasItem(const QString &name, const QList<QPair<QString, QString>> &items)
{
    const QRegularExpression rx(QLatin1String("^") + QRegularExpression::escape(name) + QLatin1String("(\\[[^\\[\\]]*\\]){0,2}$"));

    for (auto &p : items) {
        auto match = rx.match(p.first);
        if (match.hasMatch()) {
            return true;
        }
    }
    return false;
}

/*!
  Returns true if the query string of the URL contains an item whose name is
  \a name, \a name[...] or \a name[...][...].
*/
bool THttpRequest::hasQueryItem(const QString &name) const
{
    return hasItem(name, queryItemList());
}

/*!
  Returns the value of the item \a name of the query string of the URL. If there
  is no such item, an empty string is returned.
*/
QString THttpRequest::queryItemValue(const QString &name) const
{
    return queryItemValue(name, QString());
}


/*!
  Returns the value of the first item \a name in the \a items, or
  \a defaultValue if there is no such item.
*/
QString THttpRequest::itemValue(const QString &name, const QString &defaultValue, const QList<QPair<QString, QString>> &items)
{
    for (auto &p : items) {
        if (p.first == name) {
            return p.second;
        }
    }
    return defaultValue;
}

/*!
  This is an overloaded function. If the query string contains no item with the
  \a name, \a defaultValue is returned.
*/
QString THttpRequest::queryItemValue(const QString &name, const QString &defaultValue) const
{
    return itemValue(name, defaultValue, queryItemList());
}


/*!
  Returns the values of all items \a name in the \a items.
*/
QStringList THttpRequest::allItemValues(const QString &name, const QList<QPair<QString, QString>> &items)
{
    QStringList ret;
    for (auto &p : items) {
        if (p.first == name) {
            ret << p.second;
        }
    }
    return ret;
}

/*!
  Returns the values of all items whose name is equal to \a name in the query
  string of the URL, such as "a=1&a=2".
  \sa queryItemList()
*/
QStringList THttpRequest::allQueryItemValues(const QString &name) const
{
    return allItemValues(name, queryItemList());
}

/*!
  Returns the values of the items whose name is \a key[] in the query string of
  the URL, such as "foo[]=1&foo[]=2". The brackets of \a key can be omitted.
  \sa allQueryItemValues()
*/
QStringList THttpRequest::queryItemList(const QString &key) const
{
    QString k = key;
    if (!k.endsWith(QLatin1String("[]"))) {
        k += QLatin1String("[]");
    }
    return allQueryItemValues(k);
}

/*!
  Returns the list of the items whose name is \a key[][] or \a key[][...] in the
  query string of the URL.
  \sa formItemVariantList()
*/
QVariantList THttpRequest::queryItemVariantList(const QString &key) const
{
    return itemVariantList(key, queryItemList());
}

/*!
  Returns the map of the items whose name is \a key[...] in the query string of
  the URL. The keys of the map are the strings in the brackets.
  \sa formItems()
*/
QVariantMap THttpRequest::queryItems(const QString &key) const
{
    return itemMap(key, queryItemList());
}


/*!
  Returns the \a items as a map. If there are items with the same name, the last
  one remains.
*/
QVariantMap THttpRequest::itemMap(const QList<QPair<QString, QString>> &items)
{
    QVariantMap map;
    for (auto &p : items) {
        map.insert(p.first, p.second);
    }
    return map;
}

/*!
  Returns all items of the query string of the URL as a map of names and values.
  If there are items with the same name, the last one remains.
*/
QVariantMap THttpRequest::queryItems() const
{
    return itemMap(queryItemList());
}

/*!
  \fn bool THttpRequest::hasForm() const
  Returns true if the request contains form data.
*/


/*!
  Returns true if the form data contains an item whose name is \a name,
  \a name[...] or \a name[...][...].
*/
bool THttpRequest::hasFormItem(const QString &name) const
{
    return hasItem(name, formItemList());
}

/*!
  Returns the value of the item \a name of the form data. If there is no such
  item, an empty string is returned.
*/
QString THttpRequest::formItemValue(const QString &name) const
{
    return formItemValue(name, QString());
}

/*!
  This is an overloaded function. If the form data contains no item with the
  \a name, \a defaultValue is returned.
*/
QString THttpRequest::formItemValue(const QString &name, const QString &defaultValue) const
{
    return itemValue(name, defaultValue, formItemList());
}

/*!
  Returns the values of all items whose name is equal to \a name in the form
  data.
  \sa formItemList()
*/
QStringList THttpRequest::allFormItemValues(const QString &name) const
{
    return allItemValues(name, formItemList());
}

/*!
  Returns the values of the items whose name is \a key[] in the form data. The
  brackets of \a key can be omitted.
  \sa allFormItemValues()
*/
QStringList THttpRequest::formItemList(const QString &key) const
{
    QString k = key;
    if (!k.endsWith(QLatin1String("[]"))) {
        k += QLatin1String("[]");
    }
    return allFormItemValues(k);
}


/*!
  Returns the list of the items whose name is \a key[][] or \a key[][...].
*/
QVariantList THttpRequest::itemVariantList(const QString &key, const QList<QPair<QString, QString>> &items)
{
    // format of key: hoge[][foo] or hoge[][]
    QVariantList lst;
    const QRegularExpression rx(QLatin1String("^") + QRegularExpression::escape(key) + QLatin1String("\\[\\]\\[([^\\[\\]]*)\\]$"));

    for (auto &p : items) {
        auto match = rx.match(p.first);
        if (match.hasMatch()) {
            QString k = match.captured(1);
            if (k.isEmpty()) {
                lst << p.second;
            } else {
                lst << QVariantMap({{k, p.second}});
            }
        }
    }
    return lst;
}

/*!
  Returns the list of the items whose name is \a key[][] or \a key[][...] in the
  form data. The value of \a key[][] is contained as a string, and the one of
  \a key[][name] is contained as a QVariantMap that has one item, the name and
  the value.
*/
QVariantList THttpRequest::formItemVariantList(const QString &key) const
{
    return itemVariantList(key, formItemList());
}


/*!
  Returns the map of the items whose name is \a key[...], \a key[...][] or
  \a key[...][...].
*/
QVariantMap THttpRequest::itemMap(const QString &key, const QList<QPair<QString, QString>> &items)
{
    // format of key: hoge[foo], hoge[foo][] or hoge[foo][fuga]
    QVariantMap map;
    const QRegularExpression rx(QLatin1String("^") + QRegularExpression::escape(key) + QLatin1String("\\[([^\\[\\]]+)\\]$"));
    const QRegularExpression rx2(QLatin1String("^") + QRegularExpression::escape(key) + QLatin1String("\\[([^\\[\\]]+)\\]\\[([^\\[\\]]*)\\]$"));

    for (auto &p : items) {
        auto match = rx.match(p.first);
        if (match.hasMatch()) {
            map.insert(match.captured(1), p.second);

        } else {
            auto match2 = rx2.match(p.first);
            if (match2.hasMatch()) {
                QString k1 = match2.captured(1);
                QString k2 = match2.captured(2);
                QVariant v = map.value(k1);

                if (k2.isEmpty()) {
                    // QMap<QString, QVariantList>
                    auto vlst = v.toList();
                    vlst << p.second;
                    map.insert(k1, QVariant(vlst));
                } else {
                    // QMap<QString, QVariantMap>
                    auto vmap = v.toMap();
                    vmap.insert(k2, p.second);
                    map.insert(k1, QVariant(vmap));
                }
            } else {
                // do nothing
            }
        }
    }
    return map;
}

/*!
  Returns the map of the items whose name is \a key[...] in the form data. The
  keys of the map are the strings in the brackets. The value of the items
  \a key[name][] is a QVariantList, and the one of \a key[name][...] is a
  QVariantMap.

  \code
  // <input name="blog[title]" /> <input name="blog[body]" />
  auto blog = request().formItems("blog");
  auto model = Blog::create(blog);
  \endcode
  \sa formItemList(), hasFormItem()
*/
QVariantMap THttpRequest::formItems(const QString &key) const
{
    return itemMap(key, formItemList());
}

/*!
  Returns all items of the form data as a map of names and values. If there are
  items with the same name, the last one remains.
*/
QVariantMap THttpRequest::formItems() const
{
    return itemMap(formItemList());
}


/*!
  Parses the query string and the \a body according to the content type.
*/
void THttpRequest::parseBody(const QByteArray &body, const THttpRequestHeader &header, TActionContext *context)
{
    switch (method()) {
    case Tf::HttpMethod::Post:
    case Tf::HttpMethod::Put:
    case Tf::HttpMethod::Patch:
    case Tf::HttpMethod::Query: {
        QString ctype = QString::fromLatin1(header.contentType().trimmed());
        if (ctype.startsWith(QLatin1String("application/x-www-form-urlencoded"), Qt::CaseInsensitive)) {
            if (!body.isEmpty()) {
                formItemList() = THttpUtility::fromFormUrlEncoded(body);
            }
        } else if (ctype.startsWith(QLatin1String("application/json"), Qt::CaseInsensitive)) {
            QJsonParseError error;
            jsonData() = QJsonDocument::fromJson(body, &error);
            if (error.error != QJsonParseError::NoError) {
                tSystemWarn("Json data: {}\n error: {}\n at: {}", body.data(), error.errorString(),
                    error.offset);
            }
        } else if (ctype.startsWith(QLatin1String("multipart/form-data"), Qt::CaseInsensitive)) {
            // multipart/form-data
            multipartFormData() = TMultipartFormData(body, boundary(), context);
            formItemList() = multipartFormData()._postParameters;
        } else {
            tSystemWarn("unsupported content-type: {}", ctype);
        }
        break;
    }

    default:
        // do nothing
        break;
    }

    // Query parameters, regardless of the method. Parse them after the body,
    // because the parameter '_method' may override the method.
    const QByteArray path = header.path();
    const auto idx = path.indexOf('?');  // The query can contain '?' too (RFC 3986, section 3.4)

    if (idx >= 0 && idx + 1 < path.length()) {
        queryItemList() = THttpRequest::fromQuery(QString::fromLatin1(path.mid(idx + 1)));
    }
}


/*!
  Parses the \a query string, such as "a=1&b=2", and returns the list of the
  pairs of the decoded name and value.
*/
QList<QPair<QString, QString>> THttpRequest::fromQuery(const QString &query)
{
    return THttpUtility::fromFormUrlEncoded(query.toLatin1());
}


/*!
  Returns the boundary of multipart/form-data.
*/
QByteArray THttpRequest::boundary() const
{
    QByteArray boundary;
    QString contentType = _d->header.rawHeader(QByteArrayLiteral("content-type")).trimmed();

    if (contentType.startsWith(QLatin1String("multipart/form-data"), Qt::CaseInsensitive)) {
        const QStringList lst = contentType.split(QChar(';'), Tf::SkipEmptyParts, Qt::CaseSensitive);
        for (auto &bnd : lst) {
            QString string = bnd.trimmed();
            if (string.startsWith(QLatin1String("boundary="), Qt::CaseInsensitive)) {
                boundary = string.mid(9).toLatin1();
                // strip optional surrounding quotes (RFC 2046 and 7578)
                if (boundary.startsWith('"') && boundary.endsWith('"')) {
                    boundary = boundary.mid(1, boundary.size() - 2);
                }
                boundary.prepend("--");
                break;
            }
        }
    }
    return boundary;
}

/*!
  Returns the value of the cookie \a name, or an empty array if there is no such
  cookie.
  \sa TActionController::addCookie()
*/
QByteArray THttpRequest::cookie(const QString &name) const
{
    return _d->header.cookie(name);
}

/*!
  Returns all cookies of the request.
*/
QList<TCookie> THttpRequest::cookies() const
{
    return _d->header.cookies();
}

/*!
  Returns the Bearer token in the Authorization header (RFC 6750), or an empty
  array if there is no such token, it's malformed or there are two or more
  Authorization headers. The tokens in the form and in the query aren't supported.

  It only extracts the token. The application must verify it.
  \sa TActionController::renderUnauthorized()
*/
QByteArray THttpRequest::bearerToken() const
{
    const QByteArrayList fields = _d->header.rawHeaders(QByteArrayLiteral("Authorization"));
    if (fields.count() != 1) {
        return QByteArray();
    }

    const QByteArray value = fields.first().trimmed();
    if (value.left(7).toLower() != "bearer ") {
        return QByteArray();
    }

    // 1*( ALPHA / DIGIT / "-" / "." / "_" / "~" / "+" / "/" ) *"="
    const QByteArray token = value.mid(7).trimmed();
    auto it = std::find_if_not(token.begin(), token.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
            || c == '-' || c == '.' || c == '_' || c == '~' || c == '+' || c == '/';
    });
    if (it == token.begin() || !std::all_of(it, token.end(), [](char c) { return c == '='; })) {
        return QByteArray();
    }
    return token;
}

/*!
  Returns all items of the query string of the URL and the form data as a map. If
  both have an item with the same name, the one of the form data remains.
  \sa queryItems(), formItems()
*/
QVariantMap THttpRequest::allParameters() const
{
    auto params = queryItemList();
    params << formItemList();
    return itemMap(params);
}


/*!
  Generates an HTTP request from the \a byteArray received from the \a address,
  and removes the used data from it. Internal use only.
*/
THttpRequest THttpRequest::generate(QByteArray &byteArray, const QHostAddress &address, TActionContext *context)
{
    THttpRequest request;
    int from = 0;

    if (int headidx = byteArray.indexOf(Tf::CRLFCRLF, from); headidx > 0) {
        headidx += 4;
        THttpRequestHeader header(byteArray.mid(from));

        int contlen = header.contentLength();
        if (contlen <= 0) {
            request = THttpRequest(header, QByteArray(), address, context);
        } else {
            request = THttpRequest(header, byteArray.mid(headidx, contlen), address, context);
        }
        from = headidx + contlen;
    } else {
        return request;
    }

    if (from >= byteArray.length()) {
        byteArray.resize(0);
    } else {
        byteArray.remove(0, from);
    }
    return request;
}


/*!
  Returns the client written in the header field that ForwardedHeader of the
  application.ini specifies. If the peer isn't a trusted proxy, it's empty.
*/
static TForwardedHeader::Originator forwardedOriginator(const THttpRequest &request)
{
    static const TForwardedHeader::Type HeaderType = []() {
        const QString name = Tf::appSettings()->value(Tf::ForwardedHeader).toString();
        auto type = TForwardedHeader::typeFromName(name);
        if (type == TForwardedHeader::Type::None && !name.trimmed().isEmpty()) {
            Tf::warn("Invalid value of ForwardedHeader: {}", name);
        }
        return type;
    }();
    static const auto TrustedProxies = TForwardedHeader::TrustedProxies::fromStringList(Tf::appSettings()->value(Tf::TrustedProxyServers).toStringList());

    if (HeaderType == TForwardedHeader::Type::None) {
        return {};
    }

    if (!TrustedProxies.contains(request.clientAddress())) {
        return {};
    }
    return TForwardedHeader(HeaderType, request.header()).originator(TrustedProxies);
}


/*!
  Returns the IP address of the originating client by parsing the header
  Forwarded (RFC 7239) or X-Forwarded-For of the request. This is for a server
  behind reverse proxies. To enable this feature, set ForwardedHeader to the name
  of the header and TrustedProxyServers to the IP addresses of the proxy servers
  in application.ini.

  Returns the last address in the header that isn't a trusted proxy. If the
  request wasn't sent from a trusted proxy, or if the address is unknown, returns
  the same as clientAddress().
  \sa clientAddress(), originatingHost(), originatingScheme()
*/
QHostAddress THttpRequest::originatingClientAddress() const
{
    const QHostAddress address = forwardedOriginator(*this).address;
    return address.isNull() ? clientAddress() : address;
}


/*!
  Returns the host, which may include a port number, that the originating client
  requested. It's the parameter "host" of the header Forwarded sent from a trusted
  proxy, or the value of the header Host if there is no such parameter.

  The value is specified by the client, so check it before using it to create a URL.
  \sa originatingClientAddress(), originatingScheme()
*/
QByteArray THttpRequest::originatingHost() const
{
    const QByteArray host = forwardedOriginator(*this).host;
    return host.isEmpty() ? header().rawHeader(QByteArrayLiteral("Host")) : host;
}


/*!
  Returns the scheme in lower case, such as "https", that the originating client
  used. It's the parameter "proto" of the header Forwarded sent from a trusted
  proxy. Returns an empty array if there is no such parameter; it's always empty if
  ForwardedHeader in application.ini is X-Forwarded-For.
  \sa originatingClientAddress(), originatingHost()
*/
QByteArray THttpRequest::originatingScheme() const
{
    return forwardedOriginator(*this).proto;
}


/*!
  Returns the device to read the raw body of the request. It must be opened
  before reading. This object retains the ownership of the device.

  \code
  auto *body = request().rawBody();
  if (body->open(QIODevice::ReadOnly)) {
      QByteArray data = body->readAll();
  }
  \endcode
*/
QIODevice *THttpRequest::rawBody()
{
    if (!_bodyDevice) {
        if (_d->multipartFormData && !multipartFormData()._bodyFile.isEmpty()) {
            auto p = new QFile(multipartFormData()._bodyFile);
            _bodyDevice.reset(p);
        } else {
            auto p = new QBuffer(_d->bodyArray.get());
            _bodyDevice.reset(p);
        }
    }
    return _bodyDevice.get();
}


/*!
  This is an overloaded function.
*/
QJsonDocument &THttpRequest::jsonData()
{
    if (!_d->jsonData) {
        _d->jsonData.reset(new QJsonDocument{});
    }
    return *(_d->jsonData);
}


/*!
  Returns the JSON document of the body. The content type of the request must be
  "application/json". If the body isn't valid JSON, an empty document is
  returned.
  \sa hasJson()
*/
const QJsonDocument &THttpRequest::jsonData() const
{
    if (!_d->jsonData) {
        _d->jsonData.reset(new QJsonDocument{});
    }
    return *(_d->jsonData);
}


/*!
  Returns the object of multipart/form-data, which contains the uploaded files.
  It is empty if the content type of the request isn't multipart/form-data.

  \code
  auto &formdata = request().multipartFormData();
  formdata.renameUploadedFile("picture", "/var/pictures/1.png");
  \endcode
  \sa TMultipartFormData
*/
TMultipartFormData &THttpRequest::multipartFormData()
{
    if (!_d->multipartFormData) {
        _d->multipartFormData.reset(new TMultipartFormData{});
    }
    return *(_d->multipartFormData);
}


/*!
  Returns the raw body.
*/
const QByteArray &THttpRequest::bodyArray() const
{
    static const QByteArray dummy;

    if (!_d->bodyArray) {
        return dummy;
    }
    return *(_d->bodyArray);
}


/*!
  Returns the raw body.
*/
QByteArray &THttpRequest::bodyArray()
{
    if (!_d->bodyArray) {
        _d->bodyArray.reset(new QByteArray{});
    }
    return *(_d->bodyArray);
}


/*!
  Returns the list of the name and the value of the query string.
*/
const QList<QPair<QString, QString>> &THttpRequest::queryItemList() const
{
    static const QList<QPair<QString, QString>> dummy;

    if (!_d->queryItemList) {
        return dummy;
    }
    return *(_d->queryItemList);
}


/*!
  Returns the list of the name and the value of the query string.
*/
QList<QPair<QString, QString>> &THttpRequest::queryItemList()
{
    if (!_d->queryItemList) {
        _d->queryItemList.reset(new QList<QPair<QString, QString>>{});
    }
    return *(_d->queryItemList);
}


/*!
  Returns the list of the name and the value of the form data.
*/
const QList<QPair<QString, QString>> &THttpRequest::formItemList() const
{
    static const QList<QPair<QString, QString>> dummy;

    if (!_d->formItemList) {
        return dummy;
    }
    return *(_d->formItemList);
}


/*!
  Returns the list of the name and the value of the form data.
*/
QList<QPair<QString, QString>> &THttpRequest::formItemList()
{
    if (!_d->formItemList) {
        _d->formItemList.reset(new QList<QPair<QString, QString>>{});
    }
    return *(_d->formItemList);
}


/*!
  \fn const THttpRequestHeader &THttpRequest::header() const
  Returns the HTTP header of the request.
*/


/*!
  \fn QHostAddress THttpRequest::clientAddress() const
  Returns the IP address of the peer of the connection. If the server is behind
  a reverse proxy, it is the address of the proxy.
  \sa originatingClientAddress()
*/

/*!
  \fn bool THttpRequest::hasJson() const
  Returns true if the body contains valid JSON data.
*/


/*!
  \fn bool THttpRequest::hasQuery() const
  Returns true if the URL contains a query string.
*/

/*!
  \fn bool THttpRequest::isEmpty() const
  Returns true if the request has no header.
*/

/* Copyright (c) 2026, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tforwardedheader.h"
#include "tsystemglobal.h"
#include <THttpRequestHeader>
#include <algorithm>
#include <cstring>

/*!
  \class TForwardedHeader
  \brief The TForwardedHeader class parses the header field Forwarded, defined in
  RFC 7239, and finds the client on the other side of the trusted proxies.

  The field X-Forwarded-For is converted to the elements of Forwarded that have
  the parameter "for" only, so both are evaluated in the same way.

  Any client can send these fields. Only the elements added by the trusted
  proxies are reliable, which are at the end of the list.
  \sa THttpRequest::originatingClientAddress()
*/

namespace {

inline bool isSpace(char c)
{
    return c == ' ' || c == '\t';
}


inline bool isTokenChar(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
        || (c != '\0' && std::strchr("!#$%&'*+-.^_`|~", c));
}


// Obfuscated identifier, used as a node name or a port. It must have a leading underscore
bool isObfuscated(const QByteArray &str)
{
    return str.length() > 1 && str[0] == '_' && std::all_of(str.begin(), str.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '_' || c == '-';
    });
}


bool isValidPort(const QByteArray &port)
{
    return isObfuscated(port)
        || (!port.isEmpty() && port.length() <= 5 && std::all_of(port.begin(), port.end(), [](char c) { return c >= '0' && c <= '9'; }));
}


// Checks the value of 'for' or 'by', which is an IPv4 address, an IPv6 address in
// brackets, "unknown" or an obfuscated identifier, with an optional port. See RFC
// 7239, section 6.
bool isValidNode(const QByteArray &node)
{
    if (node.startsWith('[')) {
        return !TForwardedHeader::nodeAddress(node).isNull();
    }

    const int idx = node.indexOf(':');
    if (idx >= 0 && !isValidPort(node.mid(idx + 1))) {
        return false;  // Including an IPv6 address without brackets
    }
    const QByteArray name = (idx < 0) ? node : node.left(idx);
    return name.toLower() == "unknown" || isObfuscated(name) || !TForwardedHeader::nodeAddress(name).isNull();
}


// Parses the value of a field 'Forwarded'. Returns false if it's malformed or has
// an invalid node.
bool parseForwarded(const QByteArray &value, QList<TForwardedHeader::Element> &elements)
{
    const char *p = value.constData();
    const char *const end = p + value.length();
    auto skipSpaces = [&]() {
        while (p < end && isSpace(*p)) {
            ++p;
        }
    };

    TForwardedHeader::Element element;
    QByteArrayList names;  // Parameters of the current element

    for (;;) {
        skipSpaces();

        if (p < end && *p != ',' && *p != ';') {
            const char *begin = p;
            while (p < end && isTokenChar(*p)) {
                ++p;
            }
            const QByteArray name = QByteArray(begin, p - begin).toLower();
            if (name.isEmpty() || p == end || *p != '=' || names.contains(name)) {
                return false;
            }
            ++p;
            names << name;

            QByteArray val;
            if (p < end && *p == '"') {
                for (++p; p < end && *p != '"'; ++p) {
                    if (*p == '\\' && ++p == end) {
                        return false;
                    }
                    val += *p;
                }
                if (p == end) {
                    return false;  // Not closed
                }
                ++p;
            } else {
                // A node with a port or IPv6 address must be quoted, but some
                // proxies don't
                begin = p;
                while (p < end && (isTokenChar(*p) || *p == ':' || *p == '[' || *p == ']')) {
                    ++p;
                }
                val = QByteArray(begin, p - begin);
                if (val.isEmpty()) {
                    return false;
                }
            }

            if ((name == "for" || name == "by") && !isValidNode(val)) {
                return false;
            }

            if (name == "for") {
                element.forNode = val;
            } else if (name == "by") {
                element.byNode = val;
            } else if (name == "host") {
                element.host = val;
            } else if (name == "proto") {
                element.proto = val.toLower();
            }  // Ignores the extensions

            skipSpaces();
        }

        if (p == end || *p == ',') {
            if (!names.isEmpty()) {
                elements << element;
                element = TForwardedHeader::Element();
                names.clear();
            }
            if (p == end) {
                return true;
            }
        } else if (*p != ';') {
            return false;
        }
        ++p;
    }
}


void parseXForwardedFor(const QByteArray &value, QList<TForwardedHeader::Element> &elements)
{
    for (auto &str : value.split(',')) {
        TForwardedHeader::Element element;
        element.forNode = str.trimmed();
        if (!element.forNode.isEmpty()) {
            elements << element;
        }
    }
}


// Converts an IPv4-mapped IPv6 address, such as ::ffff:127.0.0.1, to IPv4
QHostAddress normalized(const QHostAddress &address)
{
    bool ok = false;
    const quint32 ipv4 = address.toIPv4Address(&ok);
    return ok ? QHostAddress(ipv4) : address;
}

}  // namespace


/*!
  Parses the fields of the \a type in the \a header. If there are multiple fields,
  they are combined in order.

  If a field Forwarded is malformed, or if a value of "for" or "by" in it isn't
  allowed by RFC 7239, none of its values are used; its elements and the ones before
  it are replaced with an element without parameters, which means an unknown client.

  RFC 7239 doesn't apply to X-Forwarded-For, so only the invalid address in it is
  regarded as unknown.
*/
TForwardedHeader::TForwardedHeader(Type type, const THttpRequestHeader &header)
{
    switch (type) {
    case Type::Forwarded:
        for (const auto &value : header.rawHeaders(QByteArrayLiteral("Forwarded"))) {
            if (!parseForwarded(value, _elements)) {
                tSystemWarn("Invalid Forwarded header: {}", value.constData());
                _elements = {Element()};
            }
        }
        break;

    case Type::XForwardedFor:
        for (const auto &value : header.rawHeaders(QByteArrayLiteral("X-Forwarded-For"))) {
            parseXForwardedFor(value, _elements);
        }
        break;

    default:
        break;
    }
}

/*!
  \fn const QList<Element> &TForwardedHeader::elements() const
  Returns the elements. The last one was added by the nearest proxy.
*/

/*!
  Returns the client on the other side of the \a proxies, which is the last node
  that isn't in the \a proxies. The host and proto are the ones in the same
  element. The address is null if the node isn't an IP address, such as "unknown",
  or if all the nodes are in the \a proxies.

  Call this only if the peer of the connection is in the \a proxies.
*/
TForwardedHeader::Originator TForwardedHeader::originator(const TrustedProxies &proxies) const
{
    Originator result;

    for (auto it = _elements.crbegin(); it != _elements.crend(); ++it) {
        result.host = it->host;
        result.proto = it->proto;

        const QHostAddress address = nodeAddress(it->forNode);
        if (address.isNull()) {
            break;
        }
        if (!proxies.contains(address)) {
            result.address = address;
            break;
        }
    }
    return result;
}

/*!
  Returns the type of the header field \a name, which is case-insensitive. An empty
  or unsupported name is Type::None.
*/
TForwardedHeader::Type TForwardedHeader::typeFromName(const QString &name)
{
    const QString str = name.trimmed().toLower();

    if (str == QLatin1String("forwarded")) {
        return Type::Forwarded;
    }
    if (str == QLatin1String("x-forwarded-for")) {
        return Type::XForwardedFor;
    }
    return Type::None;
}

/*!
  Returns the IP address of the \a node, such as "192.0.2.1", "192.0.2.1:8080" and
  "[2001:db8::1]:8080". Returns a null address if it's "unknown", an obfuscated
  identifier or invalid.
*/
QHostAddress TForwardedHeader::nodeAddress(const QByteArray &node)
{
    QByteArray host = node;
    bool bracketed = false;

    if (node.startsWith('[')) {
        const int idx = node.indexOf(']');
        if (idx < 0) {
            return QHostAddress();
        }
        const QByteArray rest = node.mid(idx + 1);
        if (!rest.isEmpty() && (rest[0] != ':' || !isValidPort(rest.mid(1)))) {
            return QHostAddress();
        }
        host = node.mid(1, idx - 1);
        bracketed = true;
    } else if (node.count(':') == 1) {
        const int idx = node.indexOf(':');
        if (!isValidPort(node.mid(idx + 1))) {
            return QHostAddress();
        }
        host = node.left(idx);
    }

    // QHostAddress accepts short forms of IPv4, such as "127.1", and scope IDs
    const bool ipv6 = host.contains(':');
    if (ipv6 ? host.contains('%') : (bracketed || host.count('.') != 3)) {
        return QHostAddress();
    }

    QHostAddress address;
    if (!address.setAddress(QString::fromLatin1(host))) {
        return QHostAddress();
    }
    return normalized(address);
}


/*!
  Returns true if the \a address is one of the proxies. An IPv4-mapped IPv6 address
  is equal to the IPv4 address.
*/
bool TForwardedHeader::TrustedProxies::contains(const QHostAddress &address) const
{
    return !address.isNull() && addresses.contains(normalized(address));
}

/*!
  Returns the proxies in the \a servers, delimited by spaces or commas. Invalid
  addresses are ignored.
*/
TForwardedHeader::TrustedProxies TForwardedHeader::TrustedProxies::fromStringList(const QStringList &servers)
{
    TrustedProxies proxies;

    for (auto &str : servers.join(QLatin1Char(' ')).replace(QLatin1Char(','), QLatin1Char(' ')).simplified().split(QLatin1Char(' '), Tf::SkipEmptyParts)) {
        QHostAddress address;
        if (address.setAddress(str)) {
            proxies.addresses << normalized(address);
        } else {
            tSystemWarn("Invalid IP address in TrustedProxyServers: {}", str);
        }
    }
    return proxies;
}

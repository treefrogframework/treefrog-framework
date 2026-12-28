#pragma once
#include <QByteArray>
#include <QByteArrayList>
#include <QHostAddress>
#include <QList>
#include <QStringList>
#include <TGlobal>

class THttpRequestHeader;


class T_CORE_EXPORT TForwardedHeader {
public:
    enum class Type {
        None = 0,
        Forwarded,  // RFC 7239
        XForwardedFor,
    };

    // Information added by one proxy
    struct Element {
        QByteArray forNode;
        QByteArray byNode;
        QByteArray host;
        QByteArray proto;
    };

    struct TrustedProxies {
        QList<QHostAddress> addresses;

        T_CORE_EXPORT bool contains(const QHostAddress &address) const;
        T_CORE_EXPORT static TrustedProxies fromStringList(const QStringList &servers);
    };

    // Client on the other side of the trusted proxies
    struct Originator {
        QHostAddress address;  // null if unknown
        QByteArray host;
        QByteArray proto;
    };

    TForwardedHeader() = default;
    TForwardedHeader(Type type, const THttpRequestHeader &header);

    const QList<Element> &elements() const { return _elements; }
    Originator originator(const TrustedProxies &proxies) const;

    static Type typeFromName(const QString &name);
    static QHostAddress nodeAddress(const QByteArray &node);

private:
    QList<Element> _elements;
};

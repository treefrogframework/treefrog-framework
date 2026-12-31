#pragma once
#include <QByteArray>
#include <QByteArrayList>
#include <QStringList>
#include <TGlobal>

class THttpRequestHeader;
class THttpResponseHeader;


class T_CORE_EXPORT TCorsPolicy {
public:
    TCorsPolicy(const QStringList &allowedOrigins, const QStringList &allowedHeaders, const QStringList &exposedHeaders, bool allowCredentials, int maxAge);

    bool isEnabled() const { return _anyOrigin || !_allowedOrigins.isEmpty(); }
    bool isPreflight(const THttpRequestHeader &request) const;
    void setPreflightHeaders(const THttpRequestHeader &request, const QByteArray &allowedMethods, THttpResponseHeader &response) const;
    void setHeaders(const THttpRequestHeader &request, THttpResponseHeader &response) const;

    static const TCorsPolicy &instance();

private:
    bool isAllowedOrigin(const QByteArray &origin) const;

    QByteArrayList _allowedOrigins;  // In lower case
    bool _anyOrigin {false};
    QByteArray _allowedHeaders;
    QByteArray _exposedHeaders;
    bool _allowCredentials {false};
    int _maxAge {0};
};

#pragma once
#include <QByteArray>
#include <QDateTime>
#include <TGlobal>
#include <THttpResponseHeader>

class QIODevice;


class T_CORE_EXPORT THttpResponse {
public:
    THttpResponse() { }
    THttpResponse(const THttpResponseHeader &header, const QByteArray &body);
    ~THttpResponse();

    THttpResponseHeader &header() { return _resHeader; }
    const THttpResponseHeader &header() const { return _resHeader; }
    bool isBodyNull() const;
    void setBody(const QByteArray &body);
    QByteArray body() const;
    void setBodyFile(const QString &filePath);
    QIODevice *bodyIODevice() { return _bodyDevice; }
    int64_t bodyLength() const { return (_bodyDevice) ? _bodyDevice->size() : 0; }
    void clear();

private:
    THttpResponseHeader _resHeader;
    QByteArray _tmpByteArray;
    QIODevice *_bodyDevice {nullptr};

    T_DISABLE_COPY(THttpResponse)
    T_DISABLE_MOVE(THttpResponse)
};


#pragma once
#include <TDatabaseContext>
#include <TAbstractActionContext>
#include <TAtomic>
#include <TAccessLog>
#include <TGlobal>
#include <QMap>
#include <QStringList>

class QIODevice;
class QHostAddress;
class THttpRequestHeader;
class THttpResponseHeader;
class THttpSocket;
class THttpRequest;
class THttpResponse;
class TApplicationServer;
class TTemporaryFile;
class TActionController;


class T_CORE_EXPORT TActionContext : public TDatabaseContext, public TAbstractActionContext {
public:
    TActionContext();
    virtual ~TActionContext();

    TTemporaryFile &createTemporaryFile();
    void stop() { _stopped = true; }
    QHostAddress clientAddress() const;
    QHostAddress originatingClientAddress() const;
    const TActionController *currentController() const override { return _currController; }
    TActionController *currentController() { return _currController; }
    const THttpRequest &httpRequest() const override { return *_httpRequest; }
    THttpRequest &httpRequest() override { return *_httpRequest; }
    void flushResponse(TActionController *controller, bool immediate);
    static int keepAliveTimeout();
    static bool isKeepAliveRequested(const THttpRequestHeader &header);
    static QByteArray createJsonError(Tf::StatusCode statusCode, const THttpRequestHeader &requestHeader, THttpResponseHeader &responseHeader);
    static TActionContext *currentActionContext();
    static void setCurrentActionContext(TActionContext *context);

protected:
    void execute(THttpRequest &request);
    void release();
    qintptr socketDescriptor() const { return _socketDesc; }
    int64_t writeResponse(Tf::StatusCode statusCode, THttpResponseHeader &header);
    int64_t writeResponse(Tf::StatusCode statusCode, THttpResponseHeader &header, const QByteArray &contentType, QIODevice *body, int64_t length);
    int64_t writeResponse(THttpResponseHeader &header, QIODevice *body, int64_t length);

    virtual int64_t writeResponse(THttpResponseHeader &, QIODevice *) { return 0; }
    virtual void flushSocket() { }
    virtual void closeSocket() { }
    virtual void emitError(int socketError);

    TAtomic<bool> _stopped {false};
    bool _immediateResponse {false};  // Sends the response immediately and closes the socket
    QStringList _autoRemoveFiles;
    qintptr _socketDesc {0};
    TAccessLogger _accessLogger;

private:
    TActionController *_currController {nullptr};
    QList<TTemporaryFile *> _tempFiles;
    THttpRequest *_httpRequest {nullptr};

    T_DISABLE_COPY(TActionContext)
    T_DISABLE_MOVE(TActionContext)
};


#pragma once
#include <TActionContext>

class THttpRequest;


class T_CORE_EXPORT TActionContextRoutine : public TActionContext {
public:
    TActionContextRoutine() = default;
    ~TActionContextRoutine() = default;
    void start(THttpRequest &request);
    void createErrorResponse(Tf::StatusCode statusCode);

    class Result {
    public:
        QByteArray response;
        QString fileName;
        bool autoRemove {false};  // Removes the file after sent
        bool keepAlive {false};
    } result;

protected:
    virtual int64_t writeResponse(THttpResponseHeader &, QIODevice *) override;
    virtual void closeSocket() override { result.keepAlive = false; }

    T_DISABLE_COPY(TActionContextRoutine)
    T_DISABLE_MOVE(TActionContextRoutine)
};

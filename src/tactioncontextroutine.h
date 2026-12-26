#pragma once
#include <TActionContext>
#include <functional>

class THttpRequest;


class T_CORE_EXPORT TActionContextRoutine : public TActionContext {
public:
    TActionContextRoutine() = default;
    ~TActionContextRoutine() = default;

    class Result {
    public:
        QByteArray response;
        QString fileName;
        bool autoRemove {false};  // Removes the file after sent
        bool keepAlive {false};
    } result;

    // 'flushed' is called when the action flushes the response before it finishes
    void start(THttpRequest &request, const std::function<void(const Result &)> &flushed = nullptr);
    void createErrorResponse(Tf::StatusCode statusCode);

protected:
    virtual int64_t writeResponse(THttpResponseHeader &, QIODevice *) override;
    virtual void flushSocket() override;
    virtual void closeSocket() override;

private:
    std::function<void(const Result &)> _flushedHandler;
    bool _flushed {false};

    T_DISABLE_COPY(TActionContextRoutine)
    T_DISABLE_MOVE(TActionContextRoutine)
};

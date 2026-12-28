#pragma once
#include <TAccessLog>
#include <TApplicationServerBase>
#include <TDatabaseContextThread>
#include <TLockQueue>
#include <TSystemGlobal>
#include <TGlobal>
#include <atomic>
#include <coroutine>
#include <exception>
#include <liburing.h>
#include <unordered_set>

class QIODevice;
class THttpHeader;
class THttpSendBuffer;
class TEpollSocket;
class TActionWorker;
class TActionController;
class TUringCoroutine;
class TUringWebSocket;


class TUringTask {
public:
    class promise_type {
    public:
        std::exception_ptr exptr;

        TUringTask get_return_object()
        {
            return TUringTask{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }
        void return_void() noexcept {}
        void unhandled_exception() { exptr = std::current_exception(); }
    };

    explicit TUringTask(std::coroutine_handle<promise_type> h) : handle(h) {}
    std::coroutine_handle<promise_type> handle {};
};


class TAwaitBase {
public:
    virtual ~TAwaitBase() { }
    virtual bool await_ready() const noexcept { return false; }
    void clear()
    {
        _cqeres = 0;
        _timedout = false;
        _sqecounter = 1;
    }
    // Advances the operation after its CQEs arrived. Returns true if the operation
    // has finished and the coroutine should be resumed, false if a next request was added.
    virtual bool advance() { return true; }

    std::coroutine_handle<TUringTask::promise_type> _handle {};
    int _cqeres {0};  // Result of the operation, -ETIME if it timed out
    bool _timedout {false};
    int _sqecounter {1};
    __kernel_timespec _timeout {};  // Must be alive until the request is submitted
};


class T_CORE_EXPORT TUringServer : public TDatabaseContextThread, public TApplicationServerBase {
    Q_OBJECT
public:
    TUringServer(int listeningSocket, QObject *parent = nullptr);  // Constructor
    ~TUringServer();

    bool isListening() const { return _listenSocket > 0; }
    bool start(bool debugMode) override;
    void stop() override;
    void setAutoReloadingEnabled(bool enable) override;
    bool isAutoReloadingEnabled() override;
    bool isStopping() const { return _stopped; }
    static TUringServer *instance(int listeningSocket = 0);

    // The following functions only add a request, which the event loop submits later.
    // Must be called in the event loop thread. They return a negative value only if the
    // request was not added. Otherwise its CQE always arrives, so 'await' and the data
    // must be alive until then.
    int addAccept(int sd, TAwaitBase *await = nullptr) const;
    int addRecv(int sd, void *buf, size_t len, int msecs = 0, TAwaitBase *await = nullptr) const;
    int addSend(int sd, const void* buf, size_t len, int flags = 0, TAwaitBase *await = nullptr) const;
    int addSendZc(int sd, const void* buf, size_t len, TAwaitBase *await = nullptr) const;
    int addSplice(int fdIn, int64_t offIn, int fdOut, size_t len, uint flags, TAwaitBase *await = nullptr) const;
    int addPoll(int sd, uint poll_mask, int msecs = 0, TAwaitBase *await = nullptr) const;
    int addWrite(int fd, const void* buf, size_t len, TAwaitBase* await = nullptr) const;
    void addResumeHandle(std::coroutine_handle<TUringTask::promise_type> handle);

protected:
    void run() override;
    void addNotifyEvent();
    void addAcceptRetryTimer();
    void cancelAccept(TAwaitBase *await);

private:
    io_uring_sqe *getSqe(uint count = 1) const;
    int addLinkTimeout(io_uring_sqe *sqe, int msecs, TAwaitBase *await) const;
    void submit() const;
    void handleCqe(const io_uring_cqe *cqe, TAwaitBase *accepter);

    mutable io_uring _ring {};
    bool _ringInitialized {false};
    std::atomic<bool> _stopped {false};
    int _listenSocket {0};
    int _notifyFd {-1};
    bool _autoReload {false};
    TLockQueue<std::coroutine_handle<TUringTask::promise_type>> _resumeHandlers;
    std::unordered_set<TUringCoroutine*> _coroutines;  // Accessed only in the event loop
    std::unordered_set<TUringWebSocket*> _webSockets;  // Accessed only in the event loop
    friend class TEpollSocket;
    friend class TUringCoroutine;
    friend class TUringWebSocket;

    T_DISABLE_COPY(TUringServer)
    T_DISABLE_MOVE(TUringServer)
};

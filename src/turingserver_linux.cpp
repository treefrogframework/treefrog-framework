/* Copyright (c) 2015-2019, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tkvsdatabasepool.h"
#include "tpublisher.h"
#include "tsqldatabasepool.h"
#include "tsystembus.h"
#include "tcorspolicy.h"
#include "tsystemglobal.h"
#include "turlroute.h"
#include "turingcoroutine.h"
#include "turingserver.h"
#include "turingwebsocket.h"
#include "tthreadpoolawaiter.h"
#include "tfcore_unix.h"
#include <QElapsedTimer>
#include <TActionWorker>
#include <TApplicationServerBase>
#include <TThreadApplicationServer>
#include <TWebApplication>
#include <netinet/tcp.h>
#include <sys/eventfd.h>

constexpr int SEND_BUF_SIZE = 128 * 1024;
constexpr int RECV_BUF_SIZE = 128 * 1024;
constexpr int SHUTDOWN_TIMEOUT = 10 * 1000;  // msecs
constexpr int MAX_ACCEPTS_AT_ONCE = 128;
constexpr uint64_t UD_NOTIFY = 0xFF00000000000000ULL;
constexpr uint64_t UD_ACCEPT_RETRY = 0xFE00000000000000ULL;
constexpr uint64_t UD_LINK_TIMEOUT_BIT = 1;  // Added to the address of TAwaitBase
static_assert(alignof(TAwaitBase) > UD_LINK_TIMEOUT_BIT);


TUringServer *TUringServer::instance(int listeningSocket)
{
    static std::unique_ptr<TUringServer> instance = [&]() {
        if (listeningSocket <= 0) {
            throw StandardException("Invalid socket", __FILE__, __LINE__);
        }
        return std::make_unique<TUringServer>(listeningSocket);
    }();
    return instance.get();
}


static void setDefferAcceptOption(int fd)
{
    int res, flag;

    flag = 2;  // secs
    res = setsockopt(fd, IPPROTO_TCP, TCP_DEFER_ACCEPT, (char *)&flag, sizeof(flag));
    if (res < 0) {
        tSystemWarn("setsockopt error [TCP_DEFER_ACCEPT] fd:{}", fd);
    }
}


static void setNonBlocking(int fd)
{
    int flags = ::fcntl(fd, F_GETFL);
    if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        tSystemWarn("fcntl error [O_NONBLOCK] fd:{}", fd);
    }
}


static void setBufferOption(int fd)
{
    int res, flag, bufsize;

    // Disable the Nagle (TCP No Delay) algorithm
    flag = 1;
    res = setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *)&flag, sizeof(flag));
    if (res < 0) {
        tSystemWarn("setsockopt error [TCP_NODELAY] fd:{}", fd);
    }

    bufsize = SEND_BUF_SIZE;
    res = setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &bufsize, sizeof(bufsize));
    if (res < 0) {
        tSystemWarn("setsockopt error [SO_SNDBUF] fd:{}", fd);
    }

    bufsize = RECV_BUF_SIZE;
    res = setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bufsize, sizeof(bufsize));
    if (res < 0) {
        tSystemWarn("setsockopt error [SO_RCVBUF] fd:{}", fd);
    }
}

TUringServer::TUringServer(int listeningSocket, QObject *parent) :
    TDatabaseContextThread(parent),
    TApplicationServerBase(),
    _listenSocket(listeningSocket)
{
    int res = io_uring_queue_init(8192, &_ring, 0);
    if (res < 0) {
        tSystemError("io_uring_queue_init error: {} [{}:{}]", strerror(-res), __FILE__, __LINE__);
        return;
    }
    _ringInitialized = true;

    // Event fd
    _notifyFd = eventfd(0, (EFD_NONBLOCK | EFD_CLOEXEC));
    if (_notifyFd < 0) {
        tSystemError("eventfd error: {} [{}:{}]", strerror(errno), __FILE__, __LINE__);
    }
}


TUringServer::~TUringServer()
{
    if (_notifyFd >= 0) {
        ::close(_notifyFd);
    }
    if (_ringInitialized) {
        io_uring_queue_exit(&_ring);
    }
}


bool TUringServer::start(bool debugMode)
{
    if (isRunning()) {
        return true;
    }

    if (!_ringInitialized || _notifyFd < 0) {
        tSystemError("io_uring is not available. Check the kernel, sysctl 'kernel.io_uring_disabled' and seccomp of the container.");
        return false;
    }

    // Loads libs
    bool res = loadLibraries();
    if (!res) {
        if (debugMode) {
            tSystemError("Failed to load application libraries.");
            return false;
        } else {
            tSystemWarn("Failed to load application libraries.");
        }
    }

    // To work a timer in main thread
    TSqlDatabasePool::instance();
    TKvsDatabasePool::instance();

    if (Tf::app()->maxNumberOfAppServers() > 1) {
        // The system bus needs the event loop of the main thread to publish to other processes
        TPublisher::instance();
    }

    TCorsPolicy::instance();  // Checks the settings
    TStaticInitializeThread::exec();
    QThread::start();
    return true;
}


void TUringServer::run()
{
    setDefferAcceptOption(_listenSocket);
    setNonBlocking(_listenSocket);  // for tf_accept4()

    // Must be added in this thread, because the kernel completes a request in the thread
    // which submitted it. Otherwise the main thread is interrupted by every notification.
    addNotifyEvent();

    TAwaitBase accepter;
    instance()->addAccept(_listenSocket, &accepter);

    __kernel_timespec ts = {
        .tv_sec = 2,   // 2 secs
        .tv_nsec = 0
    };

    std::optional<std::coroutine_handle<TUringTask::promise_type>> cohandle;
    QElapsedTimer stopTimer;
    QElapsedTimer webSocketTimer;
    webSocketTimer.start();

    for (;;) {
        // Resume handlers
        cohandle = _resumeHandlers.pop();
        if (cohandle) {
            uint64_t tmp;
            tf_read(_notifyFd, &tmp, sizeof(tmp));

            do {
                if (!cohandle->done()) {
                    cohandle->resume();
                }
            } while ((cohandle = _resumeHandlers.pop()));
        }

        if (_stopped) {
            if (!stopTimer.isValid()) {
                // Accepts no more, and waits for the requests in progress
                stopTimer.start();
                ts = { .tv_sec = 0, .tv_nsec = 200'000'000 };
                cancelAccept(&accepter);
                submit();  // The loop may end without waiting
                for (auto *coroutine : _coroutines) {
                    coroutine->closeIfWaitingRequest();
                }
                for (auto *socket : _webSockets) {
                    socket->closeByServer();
                }
            }

            if (_coroutines.empty() && _webSockets.empty()) {
                break;
            }

            if (stopTimer.hasExpired(SHUTDOWN_TIMEOUT)) {
                tSystemWarn("Shutdown timed out. Aborts {} connections.", _coroutines.size() + _webSockets.size());
                break;
            }
        }

        if (webSocketTimer.hasExpired(500)) {
            for (auto *socket : _webSockets) {
                socket->checkTimeout();
            }
            webSocketTimer.start();
        }

        // Submits all the requests added so far and waits for completions by one system call.
        // If the submission fails, the requests remain in the queue and are submitted next time.
        io_uring_cqe *cqe = nullptr;
        int res = io_uring_submit_and_wait_timeout(&_ring, &cqe, 1, &ts, nullptr);

        if (!io_uring_cq_ready(&_ring)) {
            // Returns the number of the submitted requests if timed out after submitting
            if (res >= 0 || res == -EINTR) {
                continue;
            }

            if (res == -ETIME) {
                if (_autoReload && newerLibraryExists()) {
                    tSystemInfo("Detect new library of application. Reloading the libraries.");
                    Tf::app()->exit(127);
                }
                continue;
            }

            if (res == -EAGAIN || res == -EBUSY) {
                // Out of resources temporarily
                tSystemWarn("io_uring_submit_and_wait error: {}", strerror(-res));
                Tf::msleep(1);
                continue;
            }

            tSystemError("io_uring_submit_and_wait error: {}", strerror(-res));
            break;
        }

        // Handles all the completions which have arrived
        uint head;
        uint count = 0;
        io_uring_for_each_cqe(&_ring, head, cqe) {
            count++;
            handleCqe(cqe, &accepter);
        }
        io_uring_cq_advance(&_ring, count);
    }
}


void TUringServer::handleCqe(const io_uring_cqe *cqe, TAwaitBase *accepter)
{
    void *user_data = io_uring_cqe_get_data(cqe);
    if (!user_data) {
        return;
    }

    if (user_data == (void*)UD_NOTIFY) {
        if (!(cqe->flags & IORING_CQE_F_MORE)) {
            addNotifyEvent();
        }
        return;
    }

    if (user_data == (void*)UD_ACCEPT_RETRY) {
        if (!_stopped) {
            addAccept(_listenSocket, accepter);
        }
        return;
    }

    const bool linkTimeout = (uint64_t)user_data & UD_LINK_TIMEOUT_BIT;
    auto *await = reinterpret_cast<TAwaitBase*>((uint64_t)user_data & ~UD_LINK_TIMEOUT_BIT);
    if (await == accepter) {
        // Accepts
        if (cqe->res >= 0) {
            // Starts coroutine
            int fd = cqe->res;
            int count = 0;
            do {
                setBufferOption(fd);
                TUringCoroutine::start(fd);
                if (_stopped || ++count >= MAX_ACCEPTS_AT_ONCE) {
                    break;
                }
                // Accepts the other waiting connections too, because the next completion of accept
                // is handled after all the other completions. An error is handled by addAccept().
                fd = tf_accept4(_listenSocket, nullptr, nullptr, (SOCK_CLOEXEC | SOCK_NONBLOCK));
            } while (fd >= 0);
            await->clear();  // clear
        } else {
            const int err = -cqe->res;
            switch (err) {
            case EAGAIN:
            case ECONNABORTED:
            case ECANCELED:
                // ignore
                break;
            case EINVAL:
            case EBADF:
            case ENOTSOCK:
                tSystemError("Listen socket invalid, terminating.  error: {}", strerror(err));
                Tf::app()->exit(1);  // stop() is called in the main thread
                return;
            default:
                // Temporary error such as EMFILE, accepts again after a while
                tSystemError("Accept error: {}", strerror(err));
                addAcceptRetryTimer();
                return;
            }
        }

        if (!(cqe->flags & IORING_CQE_F_MORE) && !_stopped) {
            addAccept(_listenSocket, accepter);
        }
    } else {
        tSystemDebug("cqe->res:{}  cqe->flags: {}", cqe->res, cqe->flags);
        if (linkTimeout) {
            await->_timedout = (cqe->res == -ETIME);
        } else if (!(cqe->flags & IORING_CQE_F_NOTIF)) {
            await->_cqeres = cqe->res;
        }

        // Another CQE follows if IORING_CQE_F_MORE is set, i.e. the notification of zerocopy send
        if (!(cqe->flags & IORING_CQE_F_MORE)) {
            if (--await->_sqecounter == 0 && await->_handle && !await->_handle.done()) {
                if (await->_timedout && await->_cqeres == -ECANCELED) {
                    await->_cqeres = -ETIME;
                }
                if (await->advance()) {
                    await->_handle.resume();
                }
            }
        }
    }
}


void TUringServer::addNotifyEvent()
{
    if (_notifyFd < 0) {
        tSystemError("nofify fd error  [{}:{}]", __FILE__, __LINE__);
        return;
    }

    io_uring_sqe *sqe = getSqe();
    if (!sqe) {
        return;
    }

    io_uring_prep_poll_multishot(sqe, _notifyFd, POLL_IN);
    io_uring_sqe_set_data(sqe, (void*)UD_NOTIFY);
}


void TUringServer::addAcceptRetryTimer()
{
    static __kernel_timespec ts = { .tv_sec = 0, .tv_nsec = 100'000'000 };  // 100 msecs

    io_uring_sqe *sqe = getSqe();
    if (!sqe) {
        return;
    }

    io_uring_prep_timeout(sqe, &ts, 0, 0);
    io_uring_sqe_set_data(sqe, (void*)UD_ACCEPT_RETRY);
}


void TUringServer::cancelAccept(TAwaitBase *await)
{
    io_uring_sqe *sqe = getSqe();
    if (!sqe) {
        return;
    }

    io_uring_prep_cancel(sqe, await, 0);
    io_uring_sqe_set_data(sqe, nullptr);  // Ignores the result
}

//
// Returns a SQE. Guarantees that 'count' SQEs are available in succession.
//
io_uring_sqe *TUringServer::getSqe(uint count) const
{
    if (io_uring_sq_space_left(&_ring) < count) [[unlikely]] {
        submit();
        if (io_uring_sq_space_left(&_ring) < count) {
            tSystemError("Submission queue is full  [{}:{}]", __FILE__, __LINE__);
            return nullptr;
        }
    }
    return io_uring_get_sqe(&_ring);
}

//
// Submits the requests immediately. Usually not needed, because the event loop submits
// them. If it fails, they remain in the submission queue and are submitted later.
//
void TUringServer::submit() const
{
    int res = io_uring_submit(&_ring);
    if (res < 0) [[unlikely]] {
        tSystemWarn("io_uring_submit error: {}", strerror(-res));
    }
}

//
// Links a timeout to the request 'sqe'
//
int TUringServer::addLinkTimeout(io_uring_sqe *sqe, int msecs, TAwaitBase *await) const
{
    io_uring_sqe *timeout = getSqe();
    if (!timeout) [[unlikely]] {
        return -1;
    }

    sqe->flags |= IOSQE_IO_LINK;
    await->_timeout = { .tv_sec = msecs / 1000, .tv_nsec = (msecs % 1000) * 1'000'000 };
    await->_sqecounter++;
    io_uring_prep_link_timeout(timeout, &await->_timeout, 0);
    io_uring_sqe_set_data64(timeout, (uint64_t)await | UD_LINK_TIMEOUT_BIT);
    return 0;
}


void TUringServer::stop()
{
    if (_stopped.exchange(true)) {
        return;
    }

    if (isRunning()) {
        // Wakes up the event loop
        int64_t one = 1;
        if (tf_write(_notifyFd, &one, sizeof(one)) < 0) {
            tSystemError("write error: {}.  fd:{} [{}:{}]", strerror(errno), _notifyFd, __FILE__, __LINE__);
        }
        QThread::wait();  // Finishes in SHUTDOWN_TIMEOUT
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);  // Deletes the closed WebSockets
    }

    if (!ThreadPool::globalInstance().stop(1000)) {
        // The action is using the libraries and the global objects, so they can not be released
        tSystemError("Action did not finish in time. Exits without cleanup.");
        Tf::releaseAppLoggers();
        Tf::releaseSystemLogger();
        ::_exit(1);
    }
    TStaticReleaseThread::exec();
}


void TUringServer::setAutoReloadingEnabled(bool enable)
{
    _autoReload = enable;
}


bool TUringServer::isAutoReloadingEnabled()
{
    return _autoReload;
}

//
// Prepare a accept request
//
int TUringServer::addAccept(int fd, TAwaitBase* await) const
{
    io_uring_sqe *sqe = getSqe();
    if (!sqe) [[unlikely]] {
        return -1;
    }

    io_uring_prep_accept(sqe, fd, nullptr, nullptr, (SOCK_CLOEXEC | SOCK_NONBLOCK));
    if (await) {
        await->clear();
        io_uring_sqe_set_data(sqe, await);
    }
    return 0;
}

//
// Prepare a recv request. The timeout requires 'await'.
//
int TUringServer::addRecv(int fd, void* buf, size_t len, int msecs, TAwaitBase* await) const
{
    io_uring_sqe *sqe = getSqe(2);
    if (!sqe) [[unlikely]] {
        return -1;
    }

    io_uring_prep_recv(sqe, fd, buf, len, 0);
    if (await) {
        await->clear();
        io_uring_sqe_set_data(sqe, await);
    }

    if (msecs > 0 && await) {
        addLinkTimeout(sqe, msecs, await);
    }
    return 0;
}

//
// Prepare a send request
//
int TUringServer::addSend(int fd, const void* buf, size_t len, int flags, TAwaitBase* await) const
{
    io_uring_sqe *sqe = getSqe();
    if (!sqe) [[unlikely]] {
        return -1;
    }
    io_uring_prep_send(sqe, fd, buf, len, flags);
    if (await) {
        await->clear();
        io_uring_sqe_set_data(sqe, await);
    }
    return 0;
}

//
// Prepare a zerocopy send request
//
int TUringServer::addSendZc(int fd, const void* buf, size_t len, TAwaitBase* await) const
{
    io_uring_sqe *sqe = getSqe();
    if (!sqe) [[unlikely]] {
        return -1;
    }
    io_uring_prep_send_zc(sqe, fd, buf, len, 0, 0);
    if (await) {
        await->clear();
        io_uring_sqe_set_data(sqe, await);
    }
    return 0;
}


//
// Prepare a splice request. Specify -1 to offin if fdIn is a pipe.
//
int TUringServer::addSplice(int fdin, int64_t offin, int fdout, size_t len, uint flags, TAwaitBase *await) const
{
    io_uring_sqe *sqe = getSqe();
    if (!sqe) [[unlikely]] {
        return -1;
    }

    io_uring_prep_splice(sqe, fdin, offin, fdout, -1, len, flags);
    if (await) {
        await->clear();
        io_uring_sqe_set_data(sqe, await);
    }
    return 0;
}

//
// Prepare a poll request. The timeout requires 'await'.
//
int TUringServer::addPoll(int sd, uint poll_mask, int msecs, TAwaitBase *await) const
{
    io_uring_sqe *sqe = getSqe(2);
    if (!sqe) [[unlikely]] {
        return -1;
    }

    io_uring_prep_poll_add(sqe, sd, poll_mask);
    if (await) {
        await->clear();
        io_uring_sqe_set_data(sqe, await);
    }

    if (msecs > 0 && await) {
        addLinkTimeout(sqe, msecs, await);
    }
    return 0;
}

//
// Prepare a write request
//
int TUringServer::addWrite(int fd, const void* buf, size_t len, TAwaitBase* await) const
{
    io_uring_sqe *sqe = getSqe();
    if (!sqe) [[unlikely]] {
        return -1;
    }
    io_uring_prep_write(sqe, fd, buf, len, -1);
    if (await) {
        await->clear();
        io_uring_sqe_set_data(sqe, await);
    }
    return 0;
}

//
// Prepare a event request
//
// int TUringServer::addEvent(int fd, TAwaitBase* await) const
// {
//     io_uring_sqe *sqe = io_uring_get_sqe(&_ring);
//     if (!sqe) {
//         tSystemError("io_uring_get_sqe error: {} [{}:{}]", strerror(errno), __FILE__, __LINE__);
//         return -1;
//     }

//     io_uring_prep_poll_add(sqe, fd, POLL_IN);
//     if (await) {
//         await->clear();
//         io_uring_sqe_set_data(sqe, await);
//     }
//     return io_uring_submit(&_ring);
// }


void TUringServer::addResumeHandle(std::coroutine_handle<TUringTask::promise_type> handle)
{
    _resumeHandlers.push(handle);

    int64_t one = 1;
    auto n = tf_write(_notifyFd, &one, sizeof(one));
    if (n < 0) {
        tSystemError("write error: {}.  fd:{} [{}:{}]", strerror(errno), _notifyFd, __FILE__, __LINE__);
    }
}

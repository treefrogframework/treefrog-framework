#pragma once
//
// Awaiters of io_uring for sockets and files, for internal use
//
#include "tfcore.h"
#include "turingserver.h"
#include <TSystemGlobal>
#include <algorithm>
#include <cerrno>
#include <coroutine>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

constexpr int SEND_TIMEOUT = 30 * 1000;  // msecs, while the peer receives nothing


class AsyncRecv : public TAwaitBase {
public:
    AsyncRecv(int sd, void* buffer, size_t length, int msecs) :
        _sd(sd), _buf(buffer), _len(length), _msecs(msecs) { }

    bool await_suspend(std::coroutine_handle<TUringTask::promise_type> handle)
    {
        _handle = handle;
        if (TUringServer::instance()->addRecv(_sd, _buf, _len, _msecs, this) < 0) [[unlikely]] {
            tSystemError("AsyncRecv: failed to add a request  fd:{}", _sd);
            _cqeres = -EIO;
            return false;
        }
        return true;
    }

    inline int await_resume()
    {
        return _cqeres;
    }

private:
    int _sd {0};
    void* _buf {nullptr};
    size_t _len {0};
    int _msecs {0};
};


//
// Sends all the data.
// Returns the number of bytes sent to the socket, or a negative errno.
//
class AsyncSend : public TAwaitBase {
public:
    AsyncSend(int sd, const char *buf, int64_t len) :
        _sd(sd), _buf(buf), _len(len) { }

    bool await_suspend(std::coroutine_handle<TUringTask::promise_type> handle)
    {
        _handle = handle;
        return !next();  // Not suspend if there is nothing to wait for
    }

    inline int64_t await_resume()
    {
        return (_error < 0) ? _error : _sent;
    }

    bool advance() override
    {
        switch (_state) {
        case State::Sending:
            if (_cqeres == -EAGAIN) {
                // Socket buffer is full
                _state = State::WaitForPollOut;
                return !added(TUringServer::instance()->addPoll(_sd, (POLLOUT | POLLERR | POLLHUP), SEND_TIMEOUT, this));
            }
            if (_cqeres <= 0) [[unlikely]] {
                _error = (_cqeres < 0) ? _cqeres : -EPIPE;
                return true;
            }
            _sent += _cqeres;
            break;

        case State::WaitForPollOut:
            if (_cqeres < 0) {
                _error = _cqeres;
                return true;
            }
            break;
        }
        return next();
    }

private:
    enum class State {
        Sending,
        WaitForPollOut,
    };

    // Adds a next request. Returns true if finished.
    bool next()
    {
        if (_sent >= _len) {
            return true;
        }
        // Not zerocopy, because its completion waits for an ACK of the peer (delayed ACK)
        _state = State::Sending;
        return !added(TUringServer::instance()->addSend(_sd, _buf + _sent, _len - _sent, MSG_DONTWAIT, this));
    }

    bool added(int res)
    {
        if (res < 0) [[unlikely]] {
            tSystemError("AsyncSend: failed to add a request  fd:{}", _sd);
            _error = -EIO;
            return false;
        }
        return true;
    }

    int _sd {0};
    const char *_buf {nullptr};
    int64_t _len {0};
    int64_t _sent {0};
    int64_t _error {0};
    State _state {State::Sending};
};


//
// Sends a file by splicing it to the socket through a pipe.
// Returns the number of bytes sent to the socket, or a negative errno.
//
class AsyncSendFile : public TAwaitBase {
public:
    AsyncSendFile(int sd, int fd, int64_t fileSize) :
        _sd(sd), _fd(fd), _fileSize(fileSize)
    {
        if (::pipe2(_pipefd, O_CLOEXEC) < 0) {
            _error = -errno;
            tSystemError("pipe error: {}", strerror(errno));
        }
    }

    ~AsyncSendFile()
    {
        if (_pipefd[0] >= 0) {
            ::close(_pipefd[0]);
        }

        if (_pipefd[1] >= 0) {
            ::close(_pipefd[1]);
        }
    }

    bool await_suspend(std::coroutine_handle<TUringTask::promise_type> handle)
    {
        _handle = handle;
        return !next();  // Not suspend if there is nothing to wait for
    }

    inline int64_t await_resume()
    {
        return (_error < 0) ? _error : _sent;
    }

    bool advance() override
    {
        switch (_state) {
        case State::Reading:
            if (_cqeres <= 0) [[unlikely]] {
                _error = _cqeres;  // Error, or the file was truncated if 0
                return true;
            }
            _piped += _cqeres;
            break;

        case State::Sending:
            if (_cqeres == -EAGAIN) {
                // Socket buffer is full
                _state = State::WaitForPollOut;
                return !added(TUringServer::instance()->addPoll(_sd, (POLLOUT | POLLERR | POLLHUP), SEND_TIMEOUT, this));
            }
            if (_cqeres <= 0) [[unlikely]] {
                _error = (_cqeres < 0) ? _cqeres : -EPIPE;
                return true;
            }
            _sent += _cqeres;
            break;

        case State::WaitForPollOut:
            if (_cqeres < 0) {
                _error = _cqeres;
                return true;
            }
            // In case of POLLERR or POLLHUP, the next splice returns the error
            break;
        }
        return next();
    }

private:
    enum class State {
        Reading,  // file -> pipe
        Sending,  // pipe -> socket
        WaitForPollOut,
    };

    // Adds a next request. Returns true if finished.
    bool next()
    {
        constexpr int64_t SPLICE_LEN = 256 * 1024;
        int res;

        if (_error < 0 || _sent >= _fileSize) {
            return true;
        }

        if (_piped > _sent) {
            // Sends all the data in the pipe before reading the file again
            const uint flags = SPLICE_F_MOVE | ((_piped < _fileSize) ? SPLICE_F_MORE : 0);
            _state = State::Sending;
            res = TUringServer::instance()->addSplice(_pipefd[0], -1, _sd, _piped - _sent, flags, this);
            return !added(res);
        }

        _state = State::Reading;
        res = TUringServer::instance()->addSplice(_fd, _piped, _pipefd[1], std::min(SPLICE_LEN, _fileSize - _piped), SPLICE_F_MOVE, this);
        return !added(res);
    }

    bool added(int res)
    {
        if (res < 0) [[unlikely]] {
            tSystemError("AsyncSendFile: failed to add a request  fd:{} res:{}", _sd, res);
            _error = -EIO;
            return false;
        }
        return true;
    }

    int _sd {0};
    int _fd {0};
    int64_t _fileSize {0};
    int64_t _piped {0};  // Bytes read from the file into the pipe
    int64_t _sent {0};  // Bytes sent from the pipe to the socket
    int64_t _error {0};
    int _pipefd[2] {-1, -1};
    State _state {State::Reading};
};


class AsyncWrite : public TAwaitBase {
public:
    AsyncWrite(int fd, const void *buf, size_t len) :
        _fd(fd), _buf(buf), _len(len) { }

    bool await_suspend(std::coroutine_handle<TUringTask::promise_type> handle)
    {
        _handle = handle;
        if (TUringServer::instance()->addWrite(_fd, _buf, _len, this) < 0) [[unlikely]] {
            tSystemError("AsyncWrite: failed to add a request  fd:{}", _fd);
            _cqeres = -EIO;
            return false;
        }
        return true;
    }

    inline int await_resume()
    {
        return _cqeres;
    }

private:
    int _fd {0};
    const void* _buf {nullptr};
    size_t _len {0};
};

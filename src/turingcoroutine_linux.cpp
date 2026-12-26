#include "turingcoroutine.h"
#include "turingserver.h"
#include "tthreadpoolawaiter.h"
#include "tactioncontextroutine.h"
#include "TSystemGlobal"
#include "TAppSettings"
#include "THttpRequest"
#include "TTemporaryFile"
#include <QElapsedTimer>
#include <QStack>
#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <cstddef>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

constexpr uint READ_THRESHOLD_LENGTH = 2 * 1024 * 1024;  // bytes
constexpr int SEND_TIMEOUT = 30 * 1000;  // msecs, while the peer receives nothing
constexpr int HEADER_TIMEOUT = 10 * 1000;  // msecs, to receive the whole header
constexpr int BODY_TIMEOUT = 20 * 1000;  // msecs, to receive the whole body, extended by BODY_MIN_RATE
constexpr int BODY_MIN_RATE = 500;  // bytes/sec
constexpr int LINGER_TIMEOUT = 2 * 1000;  // msecs


class AsyncRecv : public TAwaitBase {
public:
    AsyncRecv(int sd, void* buffer, size_t length, int msecs) :
        _sd(sd), _buf(buffer), _len(length), _msecs(msecs) { }

    bool await_suspend(std::coroutine_handle<TUringTask::promise_type> handle)
    {
        _handle = handle;
        if (TUringServer::instance()->addRecv(_sd, _buf, _len, _msecs, this) < 0) {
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
            if (_cqeres <= 0) {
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
        if (res < 0) {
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
            tf_close(_pipefd[0]);
        }

        if (_pipefd[1] >= 0) {
            tf_close(_pipefd[1]);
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
            if (_cqeres <= 0) {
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
            if (_cqeres <= 0) {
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
        if (res < 0) {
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
        if (TUringServer::instance()->addWrite(_fd, _buf, _len, this) < 0) {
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


template<typename Func>
class ScopeExitFunction {
public:
    explicit ScopeExitFunction(Func&& func) : _func(std::move(func)) {}
    ~ScopeExitFunction() noexcept { _func(); }
private:
    Func _func;
};


static QHostAddress getPeerAddress(int fd)
{
    sockaddr_storage addr;
    socklen_t len = sizeof(addr);

    if (::getpeername(fd, reinterpret_cast<sockaddr *>(&addr), &len) < 0) {
        return {};
    }

    if (addr.ss_family == AF_INET) {
        const auto *ad = reinterpret_cast<const sockaddr_in *>(&addr);
        return QHostAddress{ntohl(ad->sin_addr.s_addr)};
    }

    if (addr.ss_family == AF_INET6) {
        const auto *ad = reinterpret_cast<const sockaddr_in6 *>(&addr);
        Q_IPV6ADDR ipv6;
        std::memcpy(ipv6.c, &ad->sin6_addr, sizeof(ipv6.c));
        return QHostAddress{ipv6};
    }

    return {};
}


TUringCoroutine::TUringCoroutine(int socketDescriptor) :
    _sd(socketDescriptor), _peer(getPeerAddress(socketDescriptor))
{
    TUringServer::instance()->_coroutines.insert(this);
}


TUringCoroutine::~TUringCoroutine()
{
    TUringServer::instance()->_coroutines.erase(this);
    if (_sd > 0) {
        tf_close(_sd);
    }
}

//
// Closes the connection if no request is in progress. A request which has already
// arrived in the socket buffer is still processed.
//
void TUringCoroutine::closeIfWaitingRequest()
{
    if (_waitingRequest) {
        ::shutdown(_sd, SHUT_RD);  // Completes the recv request
    }
}

//
// Validates the headers about the message body. Returns 0 if valid.
//
static int validateBodyHeaders(const THttpRequestHeader &header)
{
    if (header.method().isEmpty() || header.path().isEmpty()) {
        return (int)Tf::StatusCode::BadRequest;
    }

    // Chunked request is not supported. It must be rejected, or the body would be
    // parsed as a next request.
    if (header.hasRawHeader(QByteArrayLiteral("Transfer-Encoding"))) {
        return (int)Tf::StatusCode::NotImplemented;
    }

    if (header.hasRawHeader(QByteArrayLiteral("Content-Length"))) {
        const QByteArray length = header.rawHeader(QByteArrayLiteral("Content-Length")).trimmed();
        bool valid = !length.isEmpty() && std::all_of(length.begin(), length.end(), [](char c) { return c >= '0' && c <= '9'; });
        if (valid) {
            length.toLongLong(&valid);  // Checks overflow
        }
        // Duplicate headers cause request smuggling
        const auto names = header.rawHeaderList();
        const auto count = std::count_if(names.begin(), names.end(), [](const QByteArray &name) {
            return name.compare("Content-Length", Qt::CaseInsensitive) == 0;
        });
        if (!valid || count > 1) {
            return (int)Tf::StatusCode::BadRequest;
        }
    }
    return 0;
}


static bool isContinueExpected(const THttpRequestHeader &header)
{
    return header.majorVersion() == 1 && header.minorVersion() >= 1
        && header.rawHeader(QByteArrayLiteral("Expect")).trimmed().compare("100-continue", Qt::CaseInsensitive) == 0;
}


//
// Coroutine that serves a connection until it is closed
//
TUringTask TUringCoroutine::start(int socketDescriptor)
{
    static const int64_t systemLimitBodyBytes = Tf::appSettings()->value(Tf::LimitRequestBody).toLongLong();
    static int keepAlivetimeout = Tf::appSettings()->value(Tf::HttpKeepAliveTimeout).toInt();
    constexpr int64_t BUF_SIZE = 16 * 1024;

    TUringCoroutine self{socketDescriptor};  // Must be the first, closes the socket at the last
    const int sd = self._sd;

    if (TUringServer::instance()->isStopping()) {
        self.closeIfWaitingRequest();
    }

    TActionContextRoutine routine;
    int timeout = 5000;
    QByteArray remaining;  // Received data of next requests (HTTP pipelining)

    while (timeout > 0) {
        int64_t readContentLength = 0;
        int64_t buflen = BUF_SIZE;

        // ソケット受信
        QByteArray readBuffer = std::exchange(remaining, QByteArray());
        std::optional<TTemporaryFile> fileBuffer;  // Created only if needed, because it accesses the file system
        THttpRequestHeader header;
        int errorStatus = 0;  // Status code of the error response
        bool received = !readBuffer.isEmpty();
        QElapsedTimer receiveTimer;  // Started when the first data of the header or the body arrives
        self._waitingRequest = true;

        while (header.isEmpty() || header.contentLength() > readContentLength) {
            if (!received) {
                int64_t msecs = timeout;
                if (receiveTimer.isValid()) {
                    // Limits the total time, or a client could occupy the connection by sending little by little
                    const int64_t limit = header.isEmpty() ? HEADER_TIMEOUT : BODY_TIMEOUT + readContentLength * 1000 / BODY_MIN_RATE;
                    msecs = std::min<int64_t>(msecs, limit - receiveTimer.elapsed());
                    if (msecs <= 0) {
                        errorStatus = (int)Tf::StatusCode::RequestTimeout;
                        break;
                    }
                }

                readBuffer.reserve(readBuffer.size() + buflen);

                int len = co_await AsyncRecv(sd, readBuffer.data() + readBuffer.size(), buflen, msecs);
                if (len == -ETIME && receiveTimer.isValid()) {
                    errorStatus = (int)Tf::StatusCode::RequestTimeout;
                    break;
                }
                if (len < 0) {
                    // timeout or error
                    if (len == -ETIME) {
                        tSystemDebug("Recv timer expired fd:{}", sd);
                    } else {
                        tSystemError("Recv error fd:{} error:{}", sd, strerror(-len));
                    }
                    co_return;
                }
                if (!len) {
                    tSystemWarn("Recv peer closed fd:{}", sd);
                    co_return;
                }

                readBuffer.resize(readBuffer.size() + len);
            }
            received = false;
            if (!receiveTimer.isValid()) {
                receiveTimer.start();
            }

            if (header.isEmpty()) {
                int idx = readBuffer.indexOf(Tf::CRLFCRLF);
                if (idx > 0) {
                    header = THttpRequestHeader{readBuffer};
                    readBuffer.remove(0, idx + 4);
                    receiveTimer.start();  // Restarts for the body
                    self._waitingRequest = false;

                    errorStatus = validateBodyHeaders(header);
                    if (errorStatus) {
                        break;
                    }

                    if (systemLimitBodyBytes > 0 && header.contentLength() > systemLimitBodyBytes) {
                        errorStatus = (int)Tf::StatusCode::RequestEntityTooLarge;  // Request Entity Too Large
                        break;
                    }

                    // WebSocket?
                    //TODO TODO TODO
                    QByteArray connectionHeader = header.rawHeader(QByteArrayLiteral("Connection")).toLower();
                    if (!connectionHeader.isEmpty() && connectionHeader.contains("upgrade")) {
                        QByteArray upgradeHeader = header.rawHeader(QByteArrayLiteral("Upgrade")).toLower();
                        tSystemDebug("Upgrade: {}", upgradeHeader.data());
                        if (upgradeHeader == "websocket") {
                            // Switch to WebSocket
                            // if (!handshakeForWebSocket(request.header())) {
                            //     goto socket_error;
                            // }
                            co_return;
                        }
                    }

                    if (header.contentLength() > READ_THRESHOLD_LENGTH || (header.contentLength() > 0 && header.contentType().trimmed().startsWith("multipart/form-data"))) {
                        // Writes to file buffer
                        fileBuffer.emplace();
                        if (!fileBuffer->open()) {
                            tSystemError("temporary file open error: {}  [{}:{}]", fileBuffer->fileTemplate(), __FILE__, __LINE__);
                            errorStatus = (int)Tf::StatusCode::InternalServerError;
                            break;
                        }
                        tSystemDebug("fileBuffer name: {}", fileBuffer->fileName());
                        fileBuffer->resize(0);  // truncate
                    }

                    if (header.contentLength() > readBuffer.size() && isContinueExpected(header)) {
                        // The client waits for this response before sending the body
                        static const QByteArray response = QByteArrayLiteral("HTTP/1.1 100 Continue\r\n\r\n");
                        if (co_await AsyncSend(sd, response.constData(), response.length()) != response.length()) {
                            tSystemError("Send error fd:{}", sd);
                            co_return;
                        }
                    }
                } else {
                    if (readBuffer.size() > 16 * 1024) {  // Header size over 16KB
                        errorStatus = (int)Tf::StatusCode::RequestHeaderFieldsTooLarge;  // Request Header Fields Too Large
                        break;
                    }
                    continue;
                }
            }

            // Splits off the data after the body
            const int64_t rest = header.contentLength() - readContentLength;
            const int64_t bodySize = fileBuffer ? rest : header.contentLength();
            if (readBuffer.size() > bodySize) {
                remaining = readBuffer.mid(bodySize);
                readBuffer.truncate(bodySize);
            }

            if (readBuffer.size() > 0) {
                if (fileBuffer) {
                    // Writes file buffer
                    int len = 0;
                    while (len < readBuffer.size()) {
                        int written = co_await AsyncWrite(fileBuffer->handle(), readBuffer.data() + len, readBuffer.size() - len);
                        if (written <= 0) {
                            // Error
                            tSystemError("Write error fd:{} error:{}", fileBuffer->handle(), strerror(-written));
                            co_return;
                        }
                        len += written;
                    }
                    readContentLength += len;
                    readBuffer.resize(0);
                    buflen = 256 * 1024;  // 256KB
                } else {
                    // Memory buffer
                    readContentLength = readBuffer.size();
                    buflen = std::max(header.contentLength() - (int64_t)readBuffer.size(), BUF_SIZE);
                }
            }
        }

        TActionContextRoutine::Result result;
        std::function<void(const TActionContextRoutine::Result &)> flushed;
        TThreadPoolAwaiter action([&] {
            if (fileBuffer) {
                fileBuffer->close();
                THttpRequest request{header, fileBuffer->fileName(), self._peer, &routine};
                routine.start(request, flushed);
            } else {
                THttpRequest request{header, readBuffer, self._peer, &routine};
                routine.start(request, flushed);
            }
            return routine.result;
        });
        // Sends the response while the action is running, if the action flushes it
        flushed = [&action](const TActionContextRoutine::Result &res) { action.resumeEarly(res); };

        if (!errorStatus) {
            try {
                result = co_await action;
            } catch (const ClientErrorException &e) {
                errorStatus = e.statusCode();
            } catch (const std::exception &e) {
                tSystemError("Caught Exception: {}", e.what());
                Tf::error("Caught Exception: {}", e.what());
                errorStatus = (int)Tf::StatusCode::InternalServerError;
            }
        }

        if (errorStatus) {
            tSystemWarn("Error response fd:{} status code:{}", sd, errorStatus);
            routine.createErrorResponse((Tf::StatusCode)errorStatus);
            result = routine.result;
        }

        bool sent = false;
        do {
            ScopeExitFunction removing([file = (result.autoRemove ? result.fileName : QString())]{
                if (!file.isEmpty()) {
                    QFile::remove(file);
                }
            });

            int64_t len = co_await AsyncSend(sd, result.response.constData(), result.response.length());
            if (len != result.response.length()) {
                tSystemError("Send error fd:{} res:{}", sd, len);
                break;
            }

            // File
            if (!result.fileName.isEmpty()) {
                int fd = ::open(qUtf8Printable(result.fileName), O_RDONLY | O_CLOEXEC);
                if (fd < 0) {
                    tSystemError("File open error: {}", result.fileName);
                    Tf::warn("File open error: {}", result.fileName);
                    break;
                }

                ScopeExitFunction fd_closing([fd]{ tf_close(fd); });

                struct stat st{};
                if (fstat(fd, &st) != 0) {
                    tSystemError("fstat error: {}", strerror(errno));
                    break;
                }

                const int64_t fileSize = st.st_size;
                int64_t bytes = co_await AsyncSendFile(sd, fd, fileSize);
                tSystemDebug("AsyncSendFile: sent:{}", bytes);
                if (bytes != fileSize) {
                    // Can not keep the connection because the body is incomplete
                    tSystemError("Send file error fd:{} sent:{} size:{}", sd, bytes, fileSize);
                    break;
                }
            }
            sent = true;
        } while (false);

        if (action.isResumedEarly()) {
            ::shutdown(sd, SHUT_WR);  // Tells the end of the response
            // Must not leave here until the action finishes, because it is using the variables
            co_await action.finished();
        }

        if (!sent) {
            co_return;
        }

        if (!result.keepAlive || TUringServer::instance()->isStopping()) {
            break;
        }
        timeout = keepAlivetimeout * 1000;  // msecs
    }

    // Lingering close. If the socket is closed with unread data, RST is sent and the peer
    // may lose the response.
    ::shutdown(sd, SHUT_WR);
    QElapsedTimer timer;
    timer.start();
    QByteArray discard(BUF_SIZE, Qt::Uninitialized);
    for (int64_t msecs = LINGER_TIMEOUT; msecs > 0; msecs = LINGER_TIMEOUT - timer.elapsed()) {
        if (co_await AsyncRecv(sd, discard.data(), discard.size(), msecs) <= 0) {
            break;
        }
    }
}

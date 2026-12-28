#pragma once
#include "tfcore.h"
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <unistd.h>
#include <thread>
#include <cstdint>

#ifdef Q_OS_LINUX
#include <sys/epoll.h>
#endif
#ifdef Q_OS_DARWIN
#include <pthread.h>
#endif
#ifdef Q_OS_WASM
#include <sstream>
#endif

#ifndef Q_OS_UNIX
#error "tfcore_unix.h included on a non-Unix system"
#endif

namespace {

#ifdef Q_OS_LINUX

inline int tf_ppoll(struct pollfd *fds, nfds_t nfds, const struct timespec *ts)
{
    return Tf::retryOn<EINTR, EAGAIN>([&] { return ::ppoll(fds, nfds, ts, nullptr); });
}


inline int tf_poll(struct pollfd *fds, nfds_t nfds, int timeout)
{
    struct timespec ts{timeout / 1000, (timeout % 1000) * 1000000L};
    return tf_ppoll(fds, nfds, &ts);
}


inline int tf_epoll_wait(int epfd, struct epoll_event *events,
    int maxevents, int timeout)
{
    return Tf::retryOn<EINTR>([&] { return ::epoll_wait(epfd, events, maxevents, timeout); });
}


inline int tf_epoll_ctl(int epfd, int op, int fd, struct epoll_event *event)
{
    return Tf::retryOn<EINTR>([&] { return ::epoll_ctl(epfd, op, fd, event); });
}


inline int tf_accept4(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int flags)
{
    return Tf::retryOn<EINTR>([&] { return ::accept4(sockfd, addr, addrlen, flags); });
}


inline int tf_connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen)
{
    return Tf::retryOn<EINTR>([&] { return ::connect(sockfd, addr, addrlen); });
}


inline pid_t tf_gettid()
{
    return syscall(SYS_gettid);
}


inline int tf_send(int sockfd, const void *buf, size_t len, int flags = 0)
{
    flags |= MSG_NOSIGNAL;
    return Tf::retryOn<EINTR>([&] { return ::send(sockfd, buf, len, flags); });
}

#endif  // Q_OS_LINUX

#ifdef Q_OS_DARWIN

inline int tf_poll(struct pollfd *fds, nfds_t nfds, int timeout)
{
    return Tf::retryOn<EINTR, EAGAIN>([&] { return ::poll(fds, nfds, timeout); });
}


inline pid_t tf_gettid()
{
    uint64_t tid;
    pthread_threadid_np(NULL, &tid);
    return tid;
}


inline int tf_send(int sockfd, const void *buf, size_t len, int flags = 0)
{
    return Tf::retryOn<EINTR>([&] { return ::send(sockfd, buf, len, flags); });
}

#endif  // Q_OS_DARWIN

#ifdef Q_OS_WASM

inline int tf_poll(struct pollfd *fds, nfds_t nfds, int timeout)
{
    return Tf::retryOn<EINTR, EAGAIN>([&] { return ::poll(fds, nfds, timeout); });
}


inline pid_t tf_gettid()
{
    std::ostringstream ss;
    ss << std::this_thread::get_id();
    return std::stoull(ss.str());
}


inline int tf_send(int sockfd, const void *buf, size_t len, int flags = 0)
{
    return Tf::retryOn<EINTR>([&] { return ::send(sockfd, buf, len, flags); });
}

#endif  // Q_OS_WASM

inline int tf_read(int fd, void *buf, size_t count)
{
    return Tf::retryOn<EINTR>([&] { return ::read(fd, buf, count); });
}


inline int tf_write(int fd, const void *buf, size_t count)
{
    return Tf::retryOn<EINTR>([&] { return ::write(fd, buf, count); });
}


inline int tf_recv(int sockfd, void *buf, size_t len, int flags = 0)
{
    return Tf::retryOn<EINTR>([&] { return ::recv(sockfd, buf, len, flags); });
}


inline int tf_close_socket(int sockfd)
{
    return ::close(sockfd);
}


inline int tf_socket_error()
{
    return errno;
}

// Returns true if the error means that a non-blocking socket isn't ready
inline bool tf_would_block(int error)
{
    return error == EAGAIN || error == EWOULDBLOCK || error == EINPROGRESS;
}

// Creates a non-blocking TCP socket
inline int tf_tcp_socket(int family)
{
    int fd = ::socket(family, SOCK_STREAM, IPPROTO_TCP);
    if (fd >= 0) {
        ::fcntl(fd, F_SETFD, FD_CLOEXEC);
        ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
        int on = 1;
        ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
    }
    return fd;
}


inline int tf_dup(int fd)
{
    return ::fcntl(fd, F_DUPFD, 0);
}


inline int tf_flock(int fd, int op)
{
    return Tf::retryOn<EINTR>([&] { return ::flock(fd, op); });
}

// advisory lock. exclusive:true=exclusive lock, false=shared lock
inline int tf_lockfile(int fd, bool exclusive, bool blocking)
{
    struct flock lck;

    std::memset(&lck, 0, sizeof(struct flock));
    lck.l_type = (exclusive) ? F_WRLCK : F_RDLCK;
    lck.l_whence = SEEK_SET;
    auto cmd = (blocking) ? F_SETLKW : F_SETLK;
    return Tf::retryOn<EINTR>([&] { return ::fcntl(fd, cmd, &lck); });
}


inline int tf_unlink(const char *pathname)
{
    return ::unlink(pathname);
}


inline int tf_fileno(FILE *stream)
{
    return ::fileno(stream);
}

/*!
  Waits for receive-event on a descriptor.
  Return: 0:timeout  1:event  -1:error
 */
inline int tf_poll_recv(int socket, int timeout)
{
    struct pollfd pfd = {socket, POLLIN, 0};
    int ret = tf_poll(&pfd, 1, timeout);
    return ret;
}

/*!
  Waits for write-event on a descriptor.
  Return: 0:timeout  1:event  -1:error
 */
inline int tf_poll_send(int socket, int timeout)
{
    struct pollfd pfd = {socket, POLLOUT, 0};
    int ret = tf_poll(&pfd, 1, timeout);
    return ret;
}

}  // namespace

#pragma once
#include <TGlobal>
#ifdef Q_OS_WIN
#include <QSharedMemory>
#endif
#ifdef Q_OS_LINUX
#include <pthread.h>
#endif
#ifdef Q_OS_DARWIN
#include <atomic>
#endif


class T_CORE_EXPORT TSharedMemory
#ifdef Q_OS_WIN
 : public QSharedMemory
#endif
{
public:
    TSharedMemory(const QString &name);
    ~TSharedMemory();
    bool create(size_t size);
    void unlink();
    bool attach();
    bool detach();

    void *data();
    const void *data() const;
    QString name() const;
    size_t size() const;
    size_t dataSize() const;

    bool lock();
    bool unlock();
    bool ownerDied() const { return _ownerDied; }

private:
    // Aligned so that the data area following this header is aligned
    struct alignas(16) header_t {
#ifdef Q_OS_LINUX
        pthread_mutex_t mutex;
#endif
#ifdef Q_OS_DARWIN
        std::atomic<uint64_t> owner {0};  // thread holding the lock, 0 if unlocked
#endif
    };

    bool initLock(header_t *header) const;
    void releaseLock(header_t *header) const;


#ifndef Q_OS_WIN
    QString _name;
    size_t _size {0};
    void *_ptr {nullptr};
    int _fd {0};
#else
    bool _locked {false};
#endif
    bool _ownerDied {false};

    T_DISABLE_COPY(TSharedMemory)
    T_DISABLE_MOVE(TSharedMemory)
};

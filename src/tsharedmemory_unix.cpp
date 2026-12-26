/* Copyright (c) 2022, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsharedmemory.h"
#include "tfcore.h"
#include "tsystemglobal.h"
#include <sys/types.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>


TSharedMemory::TSharedMemory(const QString &name)
{
    _name = (name.startsWith("/") ? "" : "/") + name;
}


TSharedMemory::~TSharedMemory()
{
    detach();

    if (_fd > 0) {
        tf_close(_fd);
        _fd = 0;
    }
}


bool TSharedMemory::create(size_t size)
{
    if (_ptr || size == 0 || _name.isEmpty()) {
        return false;
    }

    struct stat st;
    header_t *header = nullptr;
    int flags = 0;

    // Creates shared memory. O_EXCL is needed not to share a new one with
    // another process creating it at the same time.
    for (int i = 0; i < 100; i++) {
        // Removes the existing one, which may have a different size and
        // would be mapped with that size by the processes attaching it
        shm_unlink(qUtf8Printable(_name));

        _fd = shm_open(qUtf8Printable(_name), O_CREAT | O_EXCL | O_RDWR, S_IRUSR | S_IWUSR);
        if (_fd >= 0 || errno != EEXIST) {
            break;
        }
    }

    if (_fd < 0) {
        // error
        tSystemError("SharedMemory shm_open error.  name:{} size:{} errno:{} [{}:{}]", _name, (qulonglong)size, errno, __FILE__, __LINE__);
        goto error;
    }

    flags = fcntl(_fd, F_GETFD);
    if (flags < 0 || fcntl(_fd, F_SETFD, flags | FD_CLOEXEC) < 0) {
        tSystemError("SharedMemory fcntl error.  name:{} size:{} errno:{} [{}:{}]", _name, (qulonglong)size, errno, __FILE__, __LINE__);
        goto error;
    }

    if (fstat(_fd, &st) < 0) {
        // error
        tSystemError("SharedMemory fstat error.  name:{} size:{} errno:{} [{}:{}]", _name, (qulonglong)size, errno, __FILE__, __LINE__);
        goto error;
    }

    size = std::max(sizeof(header_t) * 10, size);
    if ((size_t)st.st_size < size) {
        if (ftruncate(_fd, size) < 0) {
            // error
            tSystemError("SharedMemory ftruncate error.  name:{} size:{} errno:{} [{}:{}]", _name, (qulonglong)size, errno, __FILE__, __LINE__);
            goto error;
        }
    }

    _ptr = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, _fd, 0);
    if (!_ptr || _ptr == MAP_FAILED) {
        // error
        tSystemError("SharedMemory mmap error.  name:{} size:{} errno:{} [{}:{}]", _name, (qulonglong)size, errno, __FILE__, __LINE__);
        goto error;
    }

    header = new (_ptr) header_t{};
    initLock(header);

    _size = size;
    tSystemDebug("SharedMemory created.  name:{} size:{}", _name, (qulonglong)_size);
    return true;

error:
    if (_fd > 0) {
        tf_close(_fd);
        _fd = 0;
    }

    _ptr = nullptr;
    _size = 0;
    return false;
}


void TSharedMemory::unlink()
{
    releaseLock((header_t *)_ptr);
    shm_unlink(qUtf8Printable(_name));
    tSystemDebug("SharedMemory unlinked.  name:{}", _name);
}


bool TSharedMemory::attach()
{
    if (_ptr || _name.isEmpty()) {
        return false;
    }

    struct stat st;
    int flags = 0;

    _fd = shm_open(qUtf8Printable(_name), O_RDWR, S_IRUSR | S_IWUSR);
    if (_fd < 0) {
        if (errno != ENOENT) {
            // error
            tSystemError("SharedMemory shm_open error.  name:{} errno:{} [{}:{}]", _name, errno, __FILE__, __LINE__);
        }
        goto error;
    }

    flags = fcntl(_fd, F_GETFD);
    if (flags < 0 || fcntl(_fd, F_SETFD, flags | FD_CLOEXEC) < 0) {
        tSystemError("SharedMemory fcntl error.  name:{} errno:{} [{}:{}]", _name, errno, __FILE__, __LINE__);
        goto error;
    }

    if (fstat(_fd, &st) < 0) {
        // error
        tSystemError("SharedMemory fstat error.  name:{} errno:{} [{}:{}]", _name, errno, __FILE__, __LINE__);
        goto error;
    }

    if ((size_t)st.st_size < sizeof(header_t)) {
        // Being created by another process
        goto error;
    }

    _ptr = mmap(nullptr, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, _fd, 0);
    if (_ptr == MAP_FAILED) {
        // error
        tSystemError("SharedMemory mmap error.  name:{} errno:{} [{}:{}]", _name, errno, __FILE__, __LINE__);
        goto error;
    }

    _size = st.st_size;
    tSystemDebug("SharedMemory attached.  name:{} size:{}", _name, (quint64)_size);
    return true;

error:
    if (_fd > 0) {
        tf_close(_fd);
        _fd = 0;
    }

    _ptr = nullptr;
    _size = 0;
    return false;
}


bool TSharedMemory::detach()
{
    if (!_ptr) {
        return false;
    }

    munmap(_ptr, _size);

    if (_fd > 0) {
        tf_close(_fd);
        _fd = 0;
    }

    _ptr = nullptr;
    _size = 0;
    tSystemDebug("SharedMemory detached.  name:{}", _name);
    return true;
}


void *TSharedMemory::data()
{
    return (char *)_ptr + sizeof(header_t);
}


const void *TSharedMemory::data() const
{
    return (char *)_ptr + sizeof(header_t);
}


QString TSharedMemory::name() const
{
    return _name;
}


size_t TSharedMemory::size() const
{
    return _size;
}


size_t TSharedMemory::dataSize() const
{
    return (_size > sizeof(header_t)) ? _size - sizeof(header_t) : 0;
}

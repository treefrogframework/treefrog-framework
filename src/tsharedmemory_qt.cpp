/* Copyright (c) 2022, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsharedmemory.h"
#include "tsystemglobal.h"
#include <QHash>
#include <QMutex>
#include <memory>

namespace {

// Keeps the shared memory created by this process until unlink() or the end of
// the process, as on the other platforms. On Windows, the shared memory is
// deleted when no one attaches it.
class Keeper {
public:
    void keep(const QString &name)
    {
        auto memory = std::make_shared<QSharedMemory>(name);
        if (!memory->attach()) {
            tSystemError("SharedMemory attach error  [{}:{}]", __FILE__, __LINE__);
            return;
        }
        QMutexLocker locker(&_mutex);
        _memories.insert(name, memory);
    }

    void release(const QString &name)
    {
        QMutexLocker locker(&_mutex);
        _memories.remove(name);
    }

    static Keeper &instance()
    {
        static auto *keeper = new Keeper;  // Not deleted, the OS releases the memory
        return *keeper;
    }

private:
    QMutex _mutex;
    QHash<QString, std::shared_ptr<QSharedMemory>> _memories;
};

}  // namespace


TSharedMemory::TSharedMemory(const QString &name) :
    QSharedMemory(name)
{ }


TSharedMemory::~TSharedMemory()
{ }


bool TSharedMemory::create(size_t sz)
{
    Keeper::instance().release(key());  // To create it again

    if (QSharedMemory::create(sz)) {
        Keeper::instance().keep(key());
        tSystemDebug("SharedMemory created.  name:{} size:{}", key(), sz);
        return true;
    }

    auto err = error();
    if (err == QSharedMemory::AlreadyExists && attach()) {
        if (size() >= sz) {
            Keeper::instance().keep(key());
            tSystemWarn("SharedMemory already exists, attached.  name:{} size:{}", key(), size());
            return true;
        }
        detach();
    }

    tSystemError("SharedMemory create error [{}].  name:{} size:{} [{}:{}]", (int)err, key(), sz, __FILE__, __LINE__);
    return false;
}


void TSharedMemory::unlink()
{
    // Deleted when the others detach it
    Keeper::instance().release(key());
}


bool TSharedMemory::attach()
{
    if (!QSharedMemory::attach()) {
        tSystemError("SharedMemory attach error  [{}:{}]", __FILE__, __LINE__);
        return false;
    }

    tSystemDebug("SharedMemory attached.  name:{} size:{}", key(), size());
    return true;
}


bool TSharedMemory::detach()
{
    _locked = false;
    return QSharedMemory::detach();
}


void *TSharedMemory::data()
{
    return QSharedMemory::data();
}


const void *TSharedMemory::data() const
{
    return QSharedMemory::data();
}


QString TSharedMemory::name() const
{
    return QSharedMemory::key();
}


size_t TSharedMemory::size() const
{
    return QSharedMemory::size();
}


size_t TSharedMemory::dataSize() const
{
    return QSharedMemory::size();
}


bool TSharedMemory::lock()
{
    if (_locked) {
        return false;  // QSharedMemory::lock() returns true for relocking
    }
    _locked = QSharedMemory::lock();
    return _locked;
}


bool TSharedMemory::unlock()
{
    _locked = false;
    return QSharedMemory::unlock();
}


bool TSharedMemory::initLock(header_t *) const
{
    return true;
}


void TSharedMemory::releaseLock(header_t *) const
{}

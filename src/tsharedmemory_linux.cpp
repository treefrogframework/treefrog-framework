/* Copyright (c) 2022, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsharedmemory.h"
#include <TSystemGlobal>
#include <pthread.h>
#include <errno.h>
#include <cstring>
#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>
#endif

constexpr int LOCK_WARNING_SECS = 5;
constexpr int LOCK_SPIN_COUNT = 100;


static inline void cpuRelax()
{
#if defined(__x86_64__) || defined(__i386__)
    _mm_pause();
#elif defined(__aarch64__)
    asm volatile("yield");
#endif
}


bool TSharedMemory::initLock(header_t *header) const
{
    if (!header) {
        return false;
    }

    // A robust mutex is unlocked by the system when the owner dies
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    pthread_mutexattr_setrobust(&attr, PTHREAD_MUTEX_ROBUST);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);  // EDEADLK for relocking by the same thread
    int res = pthread_mutex_init(&header->mutex, &attr);
    pthread_mutexattr_destroy(&attr);

    if (res) {
        tSystemError("pthread_mutex_init failed: {}", (const char *)strerror(res));
    }
    return !res;
}


void TSharedMemory::releaseLock(header_t *header) const
{
    if (header) {
        pthread_mutex_destroy(&header->mutex);
    }
}


bool TSharedMemory::lock()
{
    header_t *header = (header_t *)_ptr;
    _ownerDied = false;

    // Spins for a while before sleeping, since the lock is held only for a short time
    int res;
    int spin = LOCK_SPIN_COUNT;
    while ((res = pthread_mutex_trylock(&header->mutex)) == EBUSY && --spin > 0) {
        cpuRelax();
    }

    while (res == EBUSY || res == ETIMEDOUT) {
        if (res == ETIMEDOUT) {
            // Keeps waiting; the owner is alive
            tSystemWarn("Waiting for the lock over {} secs.  name:{}", LOCK_WARNING_SECS, _name);
        }

        struct timespec timeout;
        timespec_get(&timeout, TIME_UTC);
        timeout.tv_sec += LOCK_WARNING_SECS;
        res = pthread_mutex_timedlock(&header->mutex, &timeout);
    }

    switch (res) {
    case 0:
        break;

    case EOWNERDEAD:
        // The owner died while holding the lock, so the data may be
        // inconsistent. The caller must check ownerDied().
        tSystemWarn("Lock owner died.  name:{}", _name);
        pthread_mutex_consistent(&header->mutex);
        _ownerDied = true;
        break;

    default:
        tSystemError("pthread_mutex_lock failed: {}  name:{}", (const char *)strerror(res), _name);
        return false;
    }
    return true;
}


bool TSharedMemory::unlock()
{
    header_t *header = (header_t *)_ptr;
    pthread_mutex_unlock(&header->mutex);
    return true;
}

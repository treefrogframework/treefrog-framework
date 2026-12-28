/* Copyright (c) 2025, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsharedmemory.h"
#include <TSystemGlobal>
#include <algorithm>
#include <chrono>
#include <thread>
#include <errno.h>
#include <libproc.h>
#include <pthread.h>
#include <unistd.h>

// Robust mutexes are not supported on macOS, so the lock is a word in the
// shared memory that holds the ID of the owner thread, 0 if unlocked. Taking
// the lock and recording its owner is a single atomic operation, therefore a
// dead owner can always be detected.

constexpr auto LOCK_WARNING_INTERVAL = std::chrono::seconds(5);
constexpr auto OWNER_CHECK_INTERVAL = std::chrono::milliseconds(100);
constexpr auto MAX_SLEEP = std::chrono::microseconds(1000);
constexpr int LOCK_SPIN_COUNT = 100;
constexpr int PID_BITS = 20;  // PID_MAX is 99999

static_assert(std::atomic<uint64_t>::is_always_lock_free);


static inline void cpuRelax()
{
#if defined(__x86_64__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    asm volatile("yield");
#endif
}


// Returns the ID of the current thread; the upper bits are the thread ID,
// which is unique in the system and not reused, and the lower bits the PID.
static inline uint64_t currentOwner()
{
    uint64_t tid = 0;
    pthread_threadid_np(nullptr, &tid);
    return (tid << PID_BITS) | (uint64_t)getpid();
}


static bool isOwnerAlive(uint64_t owner)
{
    const pid_t pid = owner & ((1ULL << PID_BITS) - 1);
    const uint64_t tid = owner >> PID_BITS;

    struct proc_threadinfo info;
    errno = 0;
    int len = proc_pidinfo(pid, PROC_PIDTHREADID64INFO, tid, &info, sizeof(info));
    // Regards it as alive on other errors, such as EPERM
    return len > 0 || errno != ESRCH;
}


bool TSharedMemory::initLock(header_t *header) const
{
    if (!header) {
        return false;
    }

    header->owner.store(0, std::memory_order_release);
    return true;
}


void TSharedMemory::releaseLock(header_t *) const
{
    // do nothing
}


bool TSharedMemory::lock()
{
    header_t *header = (header_t *)_ptr;
    _ownerDied = false;

    if (!header) {
        return false;
    }

    const uint64_t self = currentOwner();
    uint64_t owner = 0;

    auto tryLock = [&]() {
        owner = 0;
        return header->owner.compare_exchange_strong(owner, self, std::memory_order_acquire, std::memory_order_relaxed);
    };

    // Spins for a while before sleeping, since the lock is held only for a short time
    for (int i = 0; i < LOCK_SPIN_COUNT; i++) {
        if (tryLock()) {
            return true;
        }
        if (owner == self) {
            tSystemError("Lock already held by the current thread.  name:{}", _name);
            return false;
        }
        cpuRelax();
    }

    auto now = std::chrono::steady_clock::now();
    auto nextCheck = now + OWNER_CHECK_INTERVAL;
    auto nextWarning = now + LOCK_WARNING_INTERVAL;
    auto sleep = std::chrono::microseconds(50);

    while (!tryLock()) {
        now = std::chrono::steady_clock::now();

        if (now >= nextCheck) {
            nextCheck = now + OWNER_CHECK_INTERVAL;
            // Only one of the waiting threads can take over the lock
            if (!isOwnerAlive(owner) && header->owner.compare_exchange_strong(owner, self, std::memory_order_acquire, std::memory_order_relaxed)) {
                // The owner died while holding the lock, so the data may be
                // inconsistent. The caller must check ownerDied().
                tSystemWarn("Lock owner died.  name:{}", _name);
                _ownerDied = true;
                return true;
            }
        }

        if (now >= nextWarning) {
            // Keeps waiting; the owner is alive
            nextWarning = now + LOCK_WARNING_INTERVAL;
            tSystemWarn("Waiting for the lock over {} secs.  name:{}", (int)LOCK_WARNING_INTERVAL.count(), _name);
        }

        std::this_thread::sleep_for(sleep);
        sleep = std::min(sleep * 2, MAX_SLEEP);
    }
    return true;
}


bool TSharedMemory::unlock()
{
    header_t *header = (header_t *)_ptr;
    if (!header) {
        return false;
    }

    uint64_t owner = currentOwner();
    if (!header->owner.compare_exchange_strong(owner, 0, std::memory_order_release, std::memory_order_relaxed)) {
        tSystemError("Lock not held by the current thread.  name:{}", _name);
        return false;
    }
    return true;
}

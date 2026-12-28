/* Copyright (c) 2022, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsharedmemorykvs.h"
#include "tsharedmemorykvsdriver.h"
#include <TActionContext>
#include <TSystemGlobal>
#include <QDataStream>
#include <QtEndian>
#include <atomic>
#include <climits>
#include <cstring>
#include <utility>
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#include <immintrin.h>
#endif
#define XXH_INLINE_ALL
#include <xxhash.h>


const void *FREE = (void *)-1;
constexpr int READ_RETRY_COUNT = 200;  // retries of a read without the lock
constexpr size_t MAX_ITEM_SIZE = UINT_MAX - 31;  // the lengths are serialized in 32 bits

namespace {

// Returns the size of the bucket serialized by QDataStream
inline size_t serializedSize(const QByteArray &key, const QByteArray &value)
{
    // length + key, expires, length + value
    return sizeof(quint32) + key.size() + sizeof(qint64) + sizeof(quint32) + value.size();
}

// Writes the byte array in the same format as QDataStream
inline char *writeBytes(char *dst, const QByteArray &bytes)
{
    quint32 len = bytes.isNull() ? 0xFFFFFFFF : (quint32)bytes.size();
    qToBigEndian(len, dst);
    dst += sizeof(len);
    if (!bytes.isEmpty()) {
        std::memcpy(dst, bytes.constData(), bytes.size());
        dst += bytes.size();
    }
    return dst;
}

// Writes the bucket into the memory block in the same format as QDataStream,
// without copying it through a temporary buffer
void serialize(char *dst, const QByteArray &key, const QByteArray &value, int64_t expires)
{
    dst = writeBytes(dst, key);
    qToBigEndian((qint64)expires, dst);
    dst += sizeof(qint64);
    writeBytes(dst, value);
}

// Reads the key and the expiration time at the beginning of the serialized
// bucket in place, without copying them nor reading the value.
// Returns a null key if the bucket is broken.
inline std::pair<QByteArray, int64_t> readKeyAndExpires(const char *bucket, size_t alcsize)
{
    if (alcsize < sizeof(quint32)) {
        return {};
    }
    quint32 len = qFromBigEndian<quint32>(bucket);
    if (len == 0xFFFFFFFF || sizeof(quint32) + (size_t)len + sizeof(qint64) > alcsize) {
        return {};
    }
    return {QByteArray::fromRawData(bucket + sizeof(quint32), len), qFromBigEndian<qint64>(bucket + sizeof(quint32) + len)};
}

// Reads the value following the key and the expiration time in the
// serialized bucket. Returns false if the bucket is broken.
inline bool readValue(const char *bucket, size_t alcsize, size_t keyLength, QByteArray &value)
{
    size_t pos = sizeof(quint32) + keyLength + sizeof(qint64);
    if (pos + sizeof(quint32) > alcsize) {
        return false;
    }
    quint32 len = qFromBigEndian<quint32>(bucket + pos);
    pos += sizeof(quint32);
    if (len == 0xFFFFFFFF) {
        value = QByteArray();  // null
        return true;
    }
    if (pos + len > alcsize) {
        return false;
    }
    value = QByteArray(bucket + pos, len);
    return true;
}

// Loads the value written by another process without the lock
template <typename T>
inline T loadRelaxed(T &v)
{
    return std::atomic_ref<T>(v).load(std::memory_order_relaxed);
}

inline void cpuRelax()
{
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
    _mm_pause();
#elif defined(__aarch64__)
    asm volatile("yield");
#endif
}

}  // namespace

struct hash_header_t {
    uintptr_t hashtg {0};
    uint tableSize {1024};
    uint count {0};
    uint freeCount {0};
    uint64_t seq {0};  // sequence number for the readers without the lock; odd while being written

    uintptr_t *hashg() { return hashtg ? (uintptr_t *)((uintptr_t)this + hashtg) : nullptr; }

    void setHashg(void *p)
    {
        std::atomic_ref<uintptr_t>(hashtg).store(p ? (uintptr_t)p - (uintptr_t)this : 0, std::memory_order_release);
    }

    void *bucketPtr(uint index)
    {
        if (index < tableSize) {
            uintptr_t g = *(hashg() + index);
            return (g && g != (uintptr_t)-1) ? (char *)this + g : (void *)g;
        } else {
            Q_ASSERT(0);
        }
        return nullptr;
    }

    void setBucketPtr(uint index, const void *ptr)
    {
        if (index < tableSize) {
            *(hashg() + index) = (ptr && ptr != FREE) ? (uintptr_t)ptr - (uintptr_t)this : (uintptr_t)ptr;
        } else {
            Q_ASSERT(0);
        }
    }
};

// The readers without the lock access these with std::atomic_ref in the
// memory shared between processes; a non-lock-free atomic uses a lock
// local to the process, which does not work there.
static_assert(std::atomic_ref<uint64_t>::is_always_lock_free);
static_assert(std::atomic_ref<uintptr_t>::is_always_lock_free);
static_assert(std::atomic_ref<uint>::is_always_lock_free);

/*!
  \class TSharedMemoryKvs
  \brief The TSharedMemoryKvs class provides a means of operating a in-memory
  KVS built in the server process.
*/


/*!
  Constructs a TSharedMemoryKvs object.
*/
TSharedMemoryKvs::TSharedMemoryKvs() :
    _database(Tf::currentDatabaseContext()->getKvsDatabase(Tf::KvsEngine::SharedMemory))
{
    _h = findHeader(driver());
}


TSharedMemoryKvs::TSharedMemoryKvs(Tf::KvsEngine engine) :
    _database(Tf::currentDatabaseContext()->getKvsDatabase(engine))
{
    _h = findHeader(driver());
}

/*!
  Destructor.
*/
TSharedMemoryKvs::~TSharedMemoryKvs()
{ }

/*!
  Initializes in-memory KVS with the given \a name and \a options.
*/
bool TSharedMemoryKvs::initialize(const QString &name, const QString &options)
{
    TSharedMemoryKvsDriver driver;

    // Uses the created memory without attaching it by the name, which may
    // have been replaced by another process
    if (!driver.create(name, options) || !createHeader(&driver)) {
        tSystemError("Failed to initialize the shared memory KVS.  name:{}", name);
        return false;
    }
    return true;
}

/*!
  Returns the header in the memory of the \a driver, or null if the memory is
  not available, e.g. it has not been initialized by the server of ID 0 yet.
*/
hash_header_t *TSharedMemoryKvs::findHeader(TSharedMemoryKvsDriver *driver)
{
    auto *header = driver ? (hash_header_t *)driver->origin() : nullptr;
    if (header && !std::atomic_ref<uintptr_t>(header->hashtg).load(std::memory_order_acquire)) {
        header = nullptr;  // Being initialized
    }
    return header;
}

/*!
  Creates the header and the hash table in the empty memory of the \a driver.
*/
hash_header_t *TSharedMemoryKvs::createHeader(TSharedMemoryKvsDriver *driver)
{
    void *ptr = driver->malloc(sizeof(hash_header_t));
    if (!ptr) {
        return nullptr;
    }

    hash_header_t *header = new (ptr) hash_header_t{};  // Initialize with the default constructor
    Q_ASSERT(header == (hash_header_t *)driver->origin());
    ptr = driver->calloc(header->tableSize, sizeof(uintptr_t));
    header->setHashg(ptr);  // Must be the last, see findHeader()
    return ptr ? header : nullptr;
}

/*!
  Cleanup the KVS.
*/
void TSharedMemoryKvs::cleanup()
{
    if (driver()) {
        driver()->cleanup();
    }
}

/*!
  Sets the \a key to hold the \a value. If the key already holds a
  value, it is overwritten, regardless of its type. Returns false if
  the total size of the key and the value is about 4GB or more, even if
  the shared memory is larger.
 */
bool TSharedMemoryKvs::set(const QByteArray &key, const QByteArray &value, int seconds)
{
    if (key.isEmpty() || seconds <= 0) {
        return false;
    }

    const int64_t now = Tf::getMSecsSinceEpoch();
    const int64_t expires = now + (int64_t)seconds * 1000;
    const size_t size = serializedSize(key, value);

    if (size > MAX_ITEM_SIZE) {
        Tf::error("Too large item.  size:{}", (quint64)size);
        return false;
    }

    if (!lock()) {
        return false;
    }

    uint idx = index(key);
    int found = -1;  // index of the key
    int ins = -1;  // first reusable index
    bool ret = false;

    // Searches the whole probe sequence for the key before inserting,
    // or else a duplicate entry would be created behind a free slot.
    for (uint i = 0; i < _h->tableSize; i++, idx = next(idx)) {
        void *pbucket = _h->bucketPtr(idx);
        if (!pbucket) {
            // end of the probe sequence
            if (ins < 0) {
                ins = idx;
            }
            break;
        }

        if (pbucket == FREE) {
            if (ins < 0) {
                ins = idx;
            }
            continue;
        }

        // checks key
        auto [bkey, bexpires] = readKeyAndExpires((const char *)pbucket, driver()->allocSize(pbucket));
        if (bkey.isNull()) {
            // error
            Q_ASSERT(0);
            ins = -1;  // does not insert into the corrupted table
            break;
        }

        if (bkey == key) {
            found = idx;
            break;
        }

        if (bexpires <= now) {
            // Removes the expired item
            remove(idx);
            if (ins < 0) {
                ins = idx;
            }
        }
    }

    if (found >= 0 || ins >= 0) {
        // Inserts data
        void *newbucket = driver()->malloc(size);
        if (!newbucket && removeExpired(found) > 0) {
            // Retries with the memory of the expired items
            newbucket = driver()->malloc(size);
        }

        if (newbucket) {
            serialize((char *)newbucket, key, value, expires);
#ifndef QT_NO_DEBUG
            {
                // Checks the format
                QByteArray data;
                QDataStream ds(&data, QIODevice::WriteOnly);
                ds << Bucket{key, expires, value};
                Q_ASSERT((size_t)data.size() == size && !std::memcmp(data.constData(), newbucket, size));
            }
#endif

            if (found >= 0) {
                // Overwrites
                driver()->free(_h->bucketPtr(found));
                _h->setBucketPtr(found, newbucket);
            } else {
                if (_h->bucketPtr(ins) == FREE) {
                    (_h->freeCount)--;
                }
                _h->setBucketPtr(ins, newbucket);
                (_h->count)++;

                // Rehash
                if (loadFactor() > 0.7) {
                    rehash();
                }
            }
            ret = true;
        } else {
            Tf::error("Not enough space/cannot allocate memory.  errno:{}", errno);
        }
    }

    unlock();  // unlock
    return ret;
}


uint TSharedMemoryKvs::find(const QByteArray &key) const
{
    if (key.isEmpty()) {
        return -1;
    }

    uint idx = index(key);

    for (uint i = 0; i < _h->tableSize; i++) {
        void *pbucket = _h->bucketPtr(idx);
        if (!pbucket) {
            break;
        }

        if (pbucket != FREE) {
            size_t alcsize = driver()->allocSize(pbucket);
            auto [bkey, _] = readKeyAndExpires((const char *)pbucket, alcsize);
            if (bkey.isNull()) {
                Q_ASSERT(0);
                break;
            }

            if (bkey == key) {
                // Found
                return idx;
            }
        }
        idx = next(idx);
    }

    return -1;
}


bool TSharedMemoryKvs::find(uint index, Bucket &bucket) const
{
    if (index >= tableSize()) {
        return false;
    }

    void *pbucket = _h->bucketPtr(index);
    if (!pbucket || pbucket == FREE) {
        return false;
    }

    size_t alcsize = driver()->allocSize(pbucket);
    if (alcsize == 0) {
        Q_ASSERT(0);
        return false;
    }

    QByteArray buf((char *)pbucket, alcsize);
    QDataStream ds(buf);
    ds >> bucket;
    return true;
}

/*!
  Returns the value associated with the \a key; otherwise
  returns an empty byte array.
 */
QByteArray TSharedMemoryKvs::get(const QByteArray &key)
{
    QByteArray value;
    if (!_h || key.isEmpty()) {
        return value;
    }

    const int64_t now = Tf::getMSecsSinceEpoch();

    // Reads without the lock (seqlock), and retries if a writer has
    // changed the data during the read
    for (int i = 0; i < READ_RETRY_COUNT; i++) {
        uint64_t seq = readSeq();
        bool ok = read(key, now, value);
        if (verifySeq(seq)) {
            if (ok) {
                return value;
            }
            break;  // broken data
        }
        cpuRelax();
    }

    // Falls back on the lock; a writer holds the lock long or died
    value.clear();
    if (!lock()) {
        return value;
    }
    read(key, now, value);
    unlock();  // unlock
    return value;
}

/*!
  Reads the value of the \a key into \a value. This is safe without the
  lock, since every offset is checked to be in the shared memory; the
  result may be inconsistent then. Returns false if the data is broken.
*/
bool TSharedMemoryKvs::read(const QByteArray &key, int64_t now, QByteArray &value) const
{
    value.clear();  // may hold an inconsistent value of the previous read

    const uint tableSize = loadRelaxed(_h->tableSize);
    const uintptr_t hashtg = loadRelaxed(_h->hashtg);
    if (!tableSize || !hashtg) {
        return false;
    }

    auto *table = (uintptr_t *)((char *)_h + hashtg);
    if (driver()->allocSize(table) < (size_t)tableSize * sizeof(uintptr_t)) {
        return false;
    }

    uint idx = XXH3_64bits(key.constData(), key.size()) % tableSize;
    for (uint i = 0; i < tableSize; i++, idx = (idx + 1) % tableSize) {
        uintptr_t g = loadRelaxed(table[idx]);
        if (!g) {
            return true;  // not found
        }
        if (g == (uintptr_t)FREE) {
            continue;
        }

        const char *pbucket = (const char *)_h + g;
        size_t alcsize = driver()->allocSize(pbucket);
        auto [bkey, bexpires] = readKeyAndExpires(pbucket, alcsize);
        if (bkey.isNull()) {
            return false;
        }

        if (bkey == key) {
            // Found; reads the value in place
            return (bexpires > now) ? readValue(pbucket, alcsize, bkey.size(), value) : true;
        }
    }
    return true;
}

/*!
  Removes the specified \a key. A key is ignored if it does
  not exist.
 */
bool TSharedMemoryKvs::remove(const QByteArray &key)
{
    if (!lock()) {
        return false;
    }
    uint idx = find(key);
    remove(idx);
    unlock();  // unlock
    return (idx < tableSize());
}


/*!
  Removes all the expired items except the item at \a skip.
  Returns the number of the removed items.
*/
uint TSharedMemoryKvs::removeExpired(uint skip)
{
    const int64_t now = Tf::getMSecsSinceEpoch();
    uint removed = 0;

    for (uint i = 0; i < _h->tableSize; i++) {
        void *pbucket = _h->bucketPtr(i);
        if (!pbucket || pbucket == FREE || i == skip) {
            continue;
        }

        auto [key, expires] = readKeyAndExpires((const char *)pbucket, driver()->allocSize(pbucket));
        if (key.isNull()) {
            // error
            Q_ASSERT(0);
            continue;
        }

        if (expires <= now) {
            remove(i);
            removed++;
        }
    }
    return removed;
}


void TSharedMemoryKvs::remove(uint index)
{
    if (index < tableSize()) {
        void *ptr = _h->bucketPtr(index);
        if (ptr && ptr != FREE) {
            driver()->free(ptr);
            _h->setBucketPtr(index, FREE);
            (_h->count)--;
            (_h->freeCount)++;
        }
    }
}

/*!
  Returns the number of items set.
*/
uint TSharedMemoryKvs::count() const
{
    return _h ? _h->count : 0;
}


uint TSharedMemoryKvs::tableSize() const
{
    return _h ? _h->tableSize : 0;
}


float TSharedMemoryKvs::loadFactor() const
{
    return _h ? (count() + _h->freeCount) / (float)_h->tableSize : 0;
}

/*!
  Removes all items from the KVS.
*/
void TSharedMemoryKvs::clear()
{
    if (!lock()) {
        return;
    }
    for (uint i = 0; i < _h->tableSize; i++) {
        void *pbucket = _h->bucketPtr(i);
        if (pbucket == FREE) {
            (_h->freeCount)--;
        } else if (pbucket) {
            driver()->free(pbucket);
            (_h->count)--;
        }
        _h->setBucketPtr(i, nullptr);
    }
    Q_ASSERT(_h->count == 0);
    Q_ASSERT(_h->freeCount == 0);
    unlock();  // unlock
}

/*!
  Executes garbage collection.
*/
void TSharedMemoryKvs::gc()
{
    for (auto it = begin(); it != end(); ++it) {
        if (it.isExpired()) {
            it.remove();
        }
    }

    if (!lock()) {
        return;
    }
    rehash();
    unlock();  // unlock
}

/*!
  Internal use.
*/
void TSharedMemoryKvs::rehash()
{
    if (loadFactor() < 0.2) {
        // do nothing
        return;
    }

    uintptr_t *const oldt = _h->hashg();
    uint oldsize = _h->tableSize;
    uint newsize = oldsize;

    // Creates new table
    if (count() / (float)_h->tableSize > 0.5) {
        newsize = oldsize * 2;  // new table size
    }

    auto *ptr = driver()->calloc(newsize, sizeof(uintptr_t));
    if (!ptr) {
        // Keeps the current table
        tSystemError("Not enough space for rehash.  table size:{}", newsize);
        return;
    }
    _h->tableSize = newsize;
    _h->setHashg(ptr);

    for (uint i = 0; i < oldsize; i++) {
        uintptr_t g = *(oldt + i);
        void *pbucket = (g && g != (uintptr_t)-1) ? (char *)_h + g : nullptr;

        if (!pbucket) {
            continue;
        }

        auto [key, _] = readKeyAndExpires((const char *)pbucket, driver()->allocSize(pbucket));  // key not copied
        if (key.isNull()) {
            Q_ASSERT(0);
            continue;
        }

        int newidx = index(key);
        while (_h->bucketPtr(newidx)) {
            newidx = next(newidx);
        }
        _h->setBucketPtr(newidx, pbucket);
    }

    _h->freeCount = 0;
    //driver()->dump();
    driver()->free(oldt);
}


uint TSharedMemoryKvs::index(const QByteArray &key) const
{
    return XXH3_64bits(key.constData(), key.size()) % _h->tableSize;
}


uint TSharedMemoryKvs::next(uint index) const
{
    return (index + 1) % _h->tableSize;
}

/*!
  Locks the shared memory segment exclusively by this process.
  If the previous owner of the lock died while holding it, all items
  are removed since they may be inconsistent. Returns false if the lock
  cannot be taken, e.g. this thread already holds it, or the shared
  memory has not been initialized; then the caller
  must not access the KVS nor unlock it.
*/
bool TSharedMemoryKvs::lock()
{
    if (!_h || !driver()->lock()) {
        return false;
    }

    uint64_t s = _h->seq;  // odd if the owner died while writing
    if (driver()->ownerDied()) {
        // The allocator has been reset
        tSystemWarn("Clears the KVS since the lock owner died");
        createHeader(driver());
    }

    // Makes the sequence number odd and larger, so that the readers
    // without the lock retry
    std::atomic_ref<uint64_t>(_h->seq).store((s + 1) | 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    return true;
}

/*!
  Releases the lock on the shared memory segment.
*/
bool TSharedMemoryKvs::unlock()
{
    if (!_h) {
        return false;
    }

    // Makes the sequence number even; the writing has finished
    std::atomic_ref<uint64_t> seq(_h->seq);
    seq.store(seq.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    return driver()->unlock();
}

/*!
  Returns the sequence number to start reading without the lock.
  Pass it to verifySeq() after the reading.
*/
uint64_t TSharedMemoryKvs::readSeq() const
{
    return std::atomic_ref<uint64_t>(_h->seq).load(std::memory_order_acquire);
}

/*!
  Returns true if the data read since readSeq() returned \a seq is
  consistent, i.e. no writer was writing then; otherwise the reading
  must be retried.
*/
bool TSharedMemoryKvs::verifySeq(uint64_t seq) const
{
    std::atomic_thread_fence(std::memory_order_acquire);
    return !(seq & 1) && std::atomic_ref<uint64_t>(_h->seq).load(std::memory_order_relaxed) == seq;
}

/*!
  Returns the Memcached driver associated with the TSharedMemoryKvs object.
*/
TSharedMemoryKvsDriver *TSharedMemoryKvs::driver()
{
#ifdef TF_NO_DEBUG
    return (_database) ? (TSharedMemoryKvsDriver *)_database->driver() : nullptr;
#else
    if (!_database || !_database->driver()) {
        return nullptr;
    }

    TSharedMemoryKvsDriver *driver = dynamic_cast<TSharedMemoryKvsDriver *>(_database->driver());
    if (!driver) {
        throw RuntimeException("cast error", __FILE__, __LINE__);
    }
    return driver;
#endif
}

/*!
  Returns the Memcached driver associated with the TSharedMemoryKvs object.
*/
const TSharedMemoryKvsDriver *TSharedMemoryKvs::driver() const
{
#ifdef TF_NO_DEBUG
    return (_database) ? (const TSharedMemoryKvsDriver *)_database->driver() : nullptr;
#else
    if (!_database || !_database->driver()) {
        return nullptr;
    }

    const TSharedMemoryKvsDriver *driver = dynamic_cast<const TSharedMemoryKvsDriver *>(_database->driver());
    if (!driver) {
        throw RuntimeException("cast error", __FILE__, __LINE__);
    }
    return driver;
#endif
}

/*!
  Locks the attached shared-memory segment for writing by this process and
  returns an STL-style iterator pointing to the first item in the KVS.
  \sa class WriteLockingIterator
*/
TSharedMemoryKvs::WriteLockingIterator TSharedMemoryKvs::begin()
{
    WriteLockingIterator it(this, (uint)-1);
    it.search();
    return it;
}

/*!
  Returns an STL-style iterator pointing just after the last item in the KVS.
  \sa class WriteLockingIterator
*/
TSharedMemoryKvs::WriteLockingIterator TSharedMemoryKvs::end()
{
    return WriteLockingIterator(this, tableSize());
}


/*!
  \class TSharedMemoryKvs::WriteLockingIterator
  \brief The WriteLockingIterator class provides an STL-style iterator with
  write-locking for TSharedMemoryKvs.
*/


TSharedMemoryKvs::WriteLockingIterator::WriteLockingIterator(TSharedMemoryKvs *hash, uint it) :
    _hash(hash), _it(it)
{
    if (_it < _hash->tableSize() || _it == (uint)-1) {
        _locked = _hash->lock();
        if (!_locked) {
            _it = _hash->tableSize();  // same as end()
        }
    }
}

/*!
  Destructor, releases the lock on the TSharedMemoryKvs object.
*/
TSharedMemoryKvs::WriteLockingIterator::~WriteLockingIterator()
{
    if (_locked) {
        _hash->unlock();
    }
}


const QByteArray &TSharedMemoryKvs::WriteLockingIterator::key() const
{
    return _tmpbk.key;
}


const QByteArray &TSharedMemoryKvs::WriteLockingIterator::value() const
{
    return _tmpbk.value;
}


bool TSharedMemoryKvs::WriteLockingIterator::isExpired() const
{
    return _tmpbk.isExpired();
}


const QByteArray &TSharedMemoryKvs::WriteLockingIterator::operator*() const
{
    return value();
}


void TSharedMemoryKvs::WriteLockingIterator::search()
{
    _tmpbk.clear();

    if (_hash->count() == 0) {
        _it = _hash->tableSize();
        return;
    }

    if (_it == _hash->tableSize()) {
        return;
    }

    while (++_it < _hash->tableSize()) {
        if (_hash->find(_it, _tmpbk)) {
            break;
        }
    }
}


TSharedMemoryKvs::WriteLockingIterator &TSharedMemoryKvs::WriteLockingIterator::operator++()
{
    search();
    return *this;
}


void TSharedMemoryKvs::WriteLockingIterator::remove()
{
    if (_it < _hash->tableSize()) {
        _hash->remove(_it);
    }
    _tmpbk.clear();
}


/*!
  \class TSharedMemoryKvs::Bucket
  \brief The Bucket class represents a data bucket for the in-memory KVS.
*/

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
#include <bit>
#include <chrono>
#include <climits>
#include <cstring>
#include <thread>
#include <utility>
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#include <immintrin.h>
#endif
#define XXH_INLINE_ALL
#include <xxhash.h>


// The hash table uses linear hashing. The table grows by one slot at a time by
// splitting a slot into two, so set() never holds the lock to move all the items.
// The slots are in segments, which are never moved; the segment 0 has
// FIRST_SEGMENT_SIZE slots, and each of the others has as many as all the
// previous ones. The items in a slot are linked with their offsets from the header.
//
// A slot and the link of an item are 64 bits, and the offset is in the lower 48
// bits of them. The upper 16 bits are:
//  slot : filter of the items in the slot. An item sets one of the bits, chosen by
//         the upper 4 bits of its hash. If the bit of a key is 0, the key is not in
//         the slot, which is known without reading the items.
//  item : upper 16 bits of the hash of its own key
//
// If the layout of the header or the items is changed, FORMAT_VERSION in
// tsharedmemoryallocator.cpp must be incremented.
constexpr uint FIRST_SEGMENT_SIZE = 1024;  // must be a power of 2
constexpr int MAX_SEGMENTS = 22;  // 2^31 slots
constexpr uint MAX_TABLE_SIZE = FIRST_SEGMENT_SIZE << (MAX_SEGMENTS - 1);
constexpr float MAX_LOAD_FACTOR = 0.7;  // items per slot
constexpr int MAX_SPLITS = 2;  // slots split by one insertion
constexpr uint GC_SLOTS = 128;  // slots checked by gc() at once
constexpr std::chrono::microseconds GC_LOCK_TIME(50);  // gc() releases the lock at this interval
constexpr uint GC_MIN_SLOTS = 1024;  // least slots checked by one gc()
constexpr uint GC_EXPIRED_RATIO = 4;  // gc() goes on while 1/4 of the items or more have expired
constexpr std::chrono::milliseconds GC_TIME_LIMIT(5);  // time limit of one gc()
constexpr uint PREFETCH_SLOTS = 8;  // slots to prefetch the items ahead

constexpr int LINK_OFFSET_BITS = 48;
constexpr uint64_t LINK_OFFSET_MASK = (1ULL << LINK_OFFSET_BITS) - 1;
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
    if (alcsize < sizeof(quint32)) [[unlikely]] {
        return {};
    }
    quint32 len = qFromBigEndian<quint32>(bucket);
    if (len == 0xFFFFFFFF || sizeof(quint32) + (size_t)len + sizeof(qint64) > alcsize) [[unlikely]] {
        return {};
    }
    return {QByteArray::fromRawData(bucket + sizeof(quint32), len), qFromBigEndian<qint64>(bucket + sizeof(quint32) + len)};
}

// Reads the value following the key and the expiration time in the
// serialized bucket. Returns false if the bucket is broken.
inline bool readValue(const char *bucket, size_t alcsize, size_t keyLength, QByteArray &value)
{
    size_t pos = sizeof(quint32) + keyLength + sizeof(qint64);
    if (pos + sizeof(quint32) > alcsize) [[unlikely]] {
        return false;
    }
    quint32 len = qFromBigEndian<quint32>(bucket + pos);
    pos += sizeof(quint32);
    if (len == 0xFFFFFFFF) {
        value = QByteArray();  // null
        return true;
    }
    if (pos + len > alcsize) [[unlikely]] {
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

// Stores the value read by another process without the lock
template <typename T>
inline void storeRelaxed(T &v, T value)
{
    std::atomic_ref<T>(v).store(value, std::memory_order_relaxed);
}

inline uint64_t hashValue(const QByteArray &key)
{
    return XXH3_64bits(key.constData(), key.size());
}

inline uint64_t linkOffset(uint64_t link)
{
    return link & LINK_OFFSET_MASK;
}

// Returns the link with the offset, keeping the upper bits
inline uint64_t linkTo(uint64_t link, uint64_t offset)
{
    return (link & ~LINK_OFFSET_MASK) | offset;
}

// Returns the bit in the filter for the hash, or for the link of the item,
// which has the same upper bits
inline uint64_t filterBit(uint64_t hash)
{
    return 1ULL << (LINK_OFFSET_BITS + (hash >> 60));
}

// Returns false if the key of the item having the link can't be of the hash
inline bool isSameHash(uint64_t link, uint64_t hash)
{
    return !((link ^ hash) & ~LINK_OFFSET_MASK);
}

// Returns the index of the slot for the hash in the table of the size. The
// slots before tableSize - base have been split, where base is the size when
// the table had the power of 2 slots.
inline uint slotIndex(uint64_t hash, uint tableSize)
{
    const uint64_t base = std::bit_floor(tableSize);
    const uint64_t idx = hash & (base - 1);
    return (uint)((idx < tableSize - base) ? (hash & (base * 2 - 1)) : idx);
}

// Returns the number of the segment containing the slot
inline int segmentOf(uint index)
{
    return (index < FIRST_SEGMENT_SIZE) ? 0 : std::bit_width(index) - std::bit_width(FIRST_SEGMENT_SIZE) + 1;
}

// Returns the index of the first slot of the segment
inline uint segmentStart(int segment)
{
    return segment ? FIRST_SEGMENT_SIZE << (segment - 1) : 0;
}

inline uint segmentSize(int segment)
{
    return segment ? segmentStart(segment) : FIRST_SEGMENT_SIZE;
}

inline void cpuRelax()
{
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
    _mm_pause();
#elif defined(__aarch64__)
    asm volatile("yield");
#endif
}

// Loads the memory into the CPU cache in advance; no error occurs at any address
inline void prefetch(const void *p)
{
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
    _mm_prefetch((const char *)p, _MM_HINT_T0);
#elif defined(__GNUC__)
    __builtin_prefetch(p);
#else
    Q_UNUSED(p);
#endif
}

// Gives the others a chance to take the lock, which is not fair
inline void yieldLock()
{
#ifdef Q_OS_WIN
    std::this_thread::yield();  // The sleep is too long, and the semaphore wakes the waiting one
#else
    std::this_thread::sleep_for(std::chrono::microseconds(50));
#endif
}

}  // namespace

// Header of an item, followed by the serialized bucket
struct item_t {
    uint64_t nextg {0};  // offset of the next item in the slot from hash_header_t, or 0, and the bits of the hash

    char *bucket() { return (char *)(this + 1); }
};

struct hash_header_t {
    uintptr_t segments[MAX_SEGMENTS] {0};  // offsets of the segments from this header
    uint tableSize {FIRST_SEGMENT_SIZE};  // number of the slots in use
    uint count {0};
    uint64_t seq {0};  // sequence number for the readers without the lock; odd while being written
    uint gcIndex {0};  // index of the slot from which the next gc() starts

    uint64_t *segment(int n) { return (uint64_t *)((char *)this + segments[n]); }

    void setSegment(int n, void *p)
    {
        std::atomic_ref<uintptr_t>(segments[n]).store(p ? (uintptr_t)p - (uintptr_t)this : 0, std::memory_order_release);
    }

    // Returns the pointer to the slot, which holds the offset of the first item or 0, and the filter
    uint64_t *slot(uint index)
    {
        Q_ASSERT(index < MAX_TABLE_SIZE);
        const int n = segmentOf(index);
        return segment(n) + (index - segmentStart(n));
    }

    // Returns the item which the link points to, or null
    item_t *item(uint64_t link)
    {
        const uint64_t g = linkOffset(link);
        return g ? (item_t *)((char *)this + g) : nullptr;
    }

    uint64_t offset(const item_t *item) const { return (uintptr_t)item - (uintptr_t)this; }
};

// The readers without the lock access these with std::atomic_ref in the
// memory shared between processes; a non-lock-free atomic uses a lock
// local to the process, which does not work there.
static_assert(std::atomic_ref<uint64_t>::is_always_lock_free);
static_assert(std::atomic_ref<uintptr_t>::is_always_lock_free);
static_assert(std::atomic_ref<uint>::is_always_lock_free);

namespace {

// Returns the size of the serialized bucket area of the item, or 0 if the item
// is broken. Without the lock, it may change at any time, so the caller must
// use the same value for all the checks of an item.
inline size_t bucketSize(const TSharedMemoryKvsDriver *driver, const item_t *item)
{
    const size_t alcsize = driver->allocSize(item);
    return (alcsize > sizeof(item_t)) ? alcsize - sizeof(item_t) : 0;
}

// Reads the key and the expiration time of the item in place.
// Returns a null key if the item is broken.
inline std::pair<QByteArray, int64_t> readItem(const TSharedMemoryKvsDriver *driver, item_t *item)
{
    return readKeyAndExpires(item->bucket(), bucketSize(driver, item));
}

}  // namespace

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
    if (header && !std::atomic_ref<uintptr_t>(header->segments[0]).load(std::memory_order_acquire)) {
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
    ptr = driver->calloc(FIRST_SEGMENT_SIZE, sizeof(uint64_t));
    header->setSegment(0, ptr);  // Must be the last, see findHeader()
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

    const uint64_t hash = hashValue(key);
    uint64_t *slot = _h->slot(slotIndex(hash, _h->tableSize));
    uint64_t *link = slot;  // link to the item of the key
    item_t *found = nullptr;
    bool removed = false;
    bool broken = false;
    bool ret = false;

    // Does not read the items if the filter shows that the key is not there
    while (*slot & filterBit(hash)) {
        item_t *item = _h->item(*link);
        if (!item) {
            break;
        }

        // checks key
        auto [bkey, bexpires] = readItem(driver(), item);
        if (bkey.isNull()) {
            // error
            Q_ASSERT(0);
            broken = true;  // does not insert into the corrupted table
            break;
        }

        if (isSameHash(item->nextg, hash) && bkey == key) {
            found = item;
            break;
        }

        if (bexpires <= now) {
            removeItem(link);  // Removes the expired item; the link points to the next one
            removed = true;
        } else {
            link = &item->nextg;
        }
    }

    if (removed) {
        updateFilter(slot);
    }

    if (!broken) {
        // Inserts data
        auto *item = (item_t *)driver()->malloc(sizeof(item_t) + size);
        if (!item && removeExpired(0, _h->tableSize, found ? _h->offset(found) : 0) > 0) {
            // Retries with the memory of the expired items
            item = (item_t *)driver()->malloc(sizeof(item_t) + size);
            if (item && found) {
                link = findLink(slot, hash, key);  // The item holding the link may have been removed
            }
        }

        if (item) {
            serialize(item->bucket(), key, value, expires);
#ifndef QT_NO_DEBUG
            {
                // Checks the format
                QByteArray data;
                QDataStream ds(&data, QIODevice::WriteOnly);
                ds << Bucket{key, expires, value};
                Q_ASSERT((size_t)data.size() == size && !std::memcmp(data.constData(), item->bucket(), size));
            }
#endif

            if (found) {
                // Overwrites
                storeRelaxed(item->nextg, found->nextg);
                storeRelaxed(*link, linkTo(*link, _h->offset(item)));
                driver()->free(found);
            } else {
                storeRelaxed(item->nextg, linkTo(hash, linkOffset(*slot)));
                storeRelaxed(*slot, linkTo(*slot, _h->offset(item)) | filterBit(hash));
                (_h->count)++;

                // More than one split, to catch up after a lack of memory
                for (int i = 0; i < MAX_SPLITS && loadFactor() > MAX_LOAD_FACTOR; i++) {
                    if (!grow()) {
                        break;
                    }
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


/*!
  Returns the pointer to the link to the item of the \a key in the \a slot,
  i.e. the slot itself or the link of the previous item, or null if not found.
  The \a hash is that of the \a key. The lock must be held.
*/
uint64_t *TSharedMemoryKvs::findLink(uint64_t *slot, uint64_t hash, const QByteArray &key) const
{
    if (!(*slot & filterBit(hash))) {
        return nullptr;
    }

    uint64_t *link = slot;
    while (item_t *item = _h->item(*link)) {
        auto [bkey, _] = readItem(driver(), item);
        if (bkey.isNull()) {
            Q_ASSERT(0);
            break;
        }

        if (isSameHash(item->nextg, hash) && bkey == key) {
            // Found
            return link;
        }
        link = &item->nextg;
    }
    return nullptr;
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
        bool ok = read(key, now, seq, value);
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
    read(key, now, readSeq(), value);
    unlock();  // unlock
    return value;
}

/*!
  Reads the value of the \a key into \a value. This is safe without the
  lock, since every offset is checked to be in the shared memory; the
  result may be inconsistent then. Pass the value of readSeq() to \a seq.
  Returns false if the data is broken, or a writer changed it.
*/
bool TSharedMemoryKvs::read(const QByteArray &key, int64_t now, uint64_t seq, QByteArray &value) const
{
    value.clear();  // may hold an inconsistent value of the previous read

    const uint tableSize = loadRelaxed(_h->tableSize);
    if (tableSize < FIRST_SEGMENT_SIZE || tableSize > MAX_TABLE_SIZE) [[unlikely]] {
        return false;
    }

    const uint64_t hash = hashValue(key);
    const uint idx = slotIndex(hash, tableSize);
    const int segno = segmentOf(idx);
    const uintptr_t segg = loadRelaxed(_h->segments[segno]);
    if (!segg) [[unlikely]] {
        return false;
    }

    auto *segment = (uint64_t *)((char *)_h + segg);
    if (driver()->allocSize(segment) < segmentSize(segno) * sizeof(uint64_t)) [[unlikely]] {
        return false;
    }

    const uint64_t slot = loadRelaxed(segment[idx - segmentStart(segno)]);
    if (!(slot & filterBit(hash))) {
        return true;  // not found
    }

    uint64_t g = linkOffset(slot);
    for (uint i = 1; g; i++) {
        if (g % alignof(item_t)) [[unlikely]] {
            return false;
        }

        item_t *item = _h->item(g);
        const size_t size = bucketSize(driver(), item);
        auto [bkey, bexpires] = readKeyAndExpires(item->bucket(), size);
        if (bkey.isNull()) [[unlikely]] {
            return false;
        }

        const uint64_t link = loadRelaxed(item->nextg);
        if (isSameHash(link, hash) && bkey == key) {
            // Found; reads the value in place
            return (bexpires > now) ? readValue(item->bucket(), size, bkey.size(), value) : true;
        }

        // The links being changed may look like a loop
        if (i % 16 == 0 && loadRelaxed(_h->seq) != seq) {
            return false;
        }
        g = linkOffset(link);
    }
    return true;  // not found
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
    const uint64_t hash = hashValue(key);
    uint64_t *slot = _h->slot(slotIndex(hash, _h->tableSize));
    uint64_t *link = findLink(slot, hash, key);
    if (link) {
        removeItem(link);
        updateFilter(slot);
    }
    unlock();  // unlock
    return (bool)link;
}


/*!
  Removes the expired items in the slots from \a first to \a last, not
  including \a last, except the item at the offset \a skip.
  Returns the number of the removed items, and adds the number of the checked
  items to \a checked if it is not null. The lock must be held.
*/
uint TSharedMemoryKvs::removeExpired(uint first, uint last, uint64_t skip, uint *checked)
{
    const int64_t now = Tf::getMSecsSinceEpoch();
    uint removed = 0;
    uint total = 0;

    for (uint i = first; i < last; i++) {
        if (i + PREFETCH_SLOTS < last) {
            // The items are scattered in the memory
            if (const item_t *item = _h->item(*_h->slot(i + PREFETCH_SLOTS))) {
                prefetch(item);
                prefetch((const char *)item + 64);
            }
        }

        uint64_t *slot = _h->slot(i);
        uint64_t *link = slot;
        const uint before = removed;

        while (item_t *item = _h->item(*link)) {
            auto [key, expires] = readItem(driver(), item);
            if (key.isNull()) {
                // error
                Q_ASSERT(0);
                break;
            }

            total++;
            if (expires <= now && linkOffset(*link) != skip) {
                removeItem(link);
                removed++;
            } else {
                link = &item->nextg;
            }
        }

        if (removed != before) {
            updateFilter(slot);
        }
    }

    if (checked) {
        *checked += total;
    }
    return removed;
}

/*!
  Removes the item which the \a link points to; then the \a link points to
  the next item. Call updateFilter() after that. The lock must be held.
*/
void TSharedMemoryKvs::removeItem(uint64_t *link)
{
    item_t *item = _h->item(*link);
    if (item) {
        storeRelaxed(*link, linkTo(*link, linkOffset(item->nextg)));
        driver()->free(item);
        (_h->count)--;
    }
}

/*!
  Makes the filter of the \a slot again from the items in it. The lock must be
  held.
*/
void TSharedMemoryKvs::updateFilter(uint64_t *slot)
{
    uint64_t filter = 0;
    for (item_t *item = _h->item(*slot); item && bucketSize(driver(), item); item = _h->item(item->nextg)) {
        filter |= filterBit(item->nextg);
    }
    storeRelaxed(*slot, filter | linkOffset(*slot));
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


/*!
  Returns the average number of the items in a slot of the hash table.
*/
float TSharedMemoryKvs::loadFactor() const
{
    return _h ? count() / (float)_h->tableSize : 0;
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
        uint64_t *slot = _h->slot(i);
        while (_h->item(*slot)) {
            removeItem(slot);
        }
        storeRelaxed(*slot, (uint64_t)0);
    }
    Q_ASSERT(_h->count == 0);
    unlock();  // unlock
}

/*!
  Executes a part of garbage collection, i.e. removes some of the expired
  items, continuing from where the previous call by any process stopped. It
  checks a small number of the slots, and more while many of the items have
  expired, up to the time limit. So its time is not proportional to the number
  of items, while some expired items are left. The lock is released at
  intervals, so other threads and processes can access the KVS in the meantime.
*/
void TSharedMemoryKvs::gc()
{
    const auto deadline = std::chrono::steady_clock::now() + GC_TIME_LIMIT;
    uint checkedSlots = 0;

    for (;;) {
        if (!lock()) {
            return;
        }

        const uint size = _h->tableSize;
        const auto start = std::chrono::steady_clock::now();
        auto now = start;
        uint checkedItems = 0;
        uint removed = 0;

        auto hasMore = [&]() {
            return checkedSlots < size && (checkedSlots < GC_MIN_SLOTS || (removed > 0 && removed * GC_EXPIRED_RATIO >= checkedItems));
        };

        do {
            const uint first = (_h->gcIndex < size) ? _h->gcIndex : 0;
            const uint last = first + std::min(size - first, GC_SLOTS);
            removed += removeExpired(first, last, 0, &checkedItems);
            _h->gcIndex = last;
            checkedSlots += last - first;
            now = std::chrono::steady_clock::now();
        } while (hasMore() && now - start < GC_LOCK_TIME);
        unlock();  // unlock

        if (!hasMore() || now >= deadline) {
            break;
        }
        yieldLock();
    }
}

/*!
  Adds a slot to the hash table and moves the items for it from the slot to be
  split. Returns false if there is no memory for it; then the table is not
  changed. The lock must be held.
*/
bool TSharedMemoryKvs::grow()
{
    const uint newidx = _h->tableSize;
    if (newidx >= MAX_TABLE_SIZE) {
        return false;
    }

    const int segno = segmentOf(newidx);
    if (!_h->segments[segno]) {
        // Not cleared, since a slot is not read until it is added
        void *ptr = driver()->malloc(segmentSize(segno) * sizeof(uint64_t));
        if (!ptr) {
            tSystemDebug("Not enough space for the hash table.  table size:{}", newidx);
            return false;
        }
        _h->setSegment(segno, ptr);
    }

    const uint base = std::bit_floor(newidx);
    uint64_t *slot = _h->slot(newidx - base);  // the slot to be split
    uint64_t *newslot = _h->slot(newidx);
    uint64_t *link = slot;
    uint64_t *newlink = newslot;
    storeRelaxed(*newslot, (uint64_t)0);

    while (item_t *item = _h->item(*link)) {
        auto [key, _] = readItem(driver(), item);  // key not copied
        if (key.isNull()) {
            Q_ASSERT(0);
            break;
        }

        if (hashValue(key) & base) {
            // Moves the item
            storeRelaxed(*newlink, linkTo(*newlink, linkOffset(*link)));
            storeRelaxed(*link, linkTo(*link, linkOffset(item->nextg)));
            newlink = &item->nextg;
        } else {
            link = &item->nextg;
        }
    }
    storeRelaxed(*newlink, linkTo(*newlink, 0));
    updateFilter(slot);
    updateFilter(newslot);
    storeRelaxed(_h->tableSize, newidx + 1);
    return true;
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
    _item = 0;

    if (_it == _hash->tableSize()) {
        return;
    }

    if (_hash->count() == 0) {
        _it = _hash->tableSize();
        return;
    }

    for (;;) {
        while (!_next) {
            if (++_it >= _hash->tableSize()) {
                return;  // end
            }
            _next = linkOffset(*_hash->_h->slot(_it));
        }

        _item = _next;
        item_t *item = _hash->_h->item(_item);
        const size_t size = bucketSize(_hash->driver(), item);
        if (!size) {
            // error
            Q_ASSERT(0);
            _item = _next = 0;
            continue;
        }

        _next = linkOffset(item->nextg);
        QByteArray buf = QByteArray::fromRawData(item->bucket(), size);
        QDataStream ds(buf);
        ds >> _tmpbk;
        return;
    }
}


TSharedMemoryKvs::WriteLockingIterator &TSharedMemoryKvs::WriteLockingIterator::operator++()
{
    search();
    return *this;
}


void TSharedMemoryKvs::WriteLockingIterator::remove()
{
    if (_item) {
        uint64_t *slot = _hash->_h->slot(_it);
        uint64_t *link = slot;
        while (linkOffset(*link) && linkOffset(*link) != _item) {
            link = &_hash->_h->item(*link)->nextg;
        }
        _hash->removeItem(link);
        _hash->updateFilter(slot);
        _item = 0;
    }
    _tmpbk.clear();
}


/*!
  \class TSharedMemoryKvs::Bucket
  \brief The Bucket class represents a data bucket for the in-memory KVS.
*/

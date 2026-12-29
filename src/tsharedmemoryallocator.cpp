/* Copyright (c) 2022, AOYAMA Kazuharu
 * All rights reserved.
 *
 * This software may be used and distributed according to the terms of
 * the New BSD License, which is incorporated herein by reference.
 */

#include "tsharedmemoryallocator.h"
#include "tsharedmemory.h"
#include "tsystemglobal.h"
#include <atomic>
#include <cstring>
#include <cerrno>
#include <cstdint>
#include <bit>

constexpr ushort CHECKDIGITS = 0x08C0;
constexpr uint64_t FORMAT_VERSION =  2;  // must be incremented if the layout of the data in the shared memory is changed, including that of TSharedMemoryKvs
constexpr int BLOCK_SIZE_BITS = 47;  // bits of the block size, 128TB

// Max size of a block; limited by size_t on 32-bit platforms
constexpr size_t MAX_BLOCK_SIZE = ((1ULL << BLOCK_SIZE_BITS) - 1 < SIZE_MAX) ? (size_t)((1ULL << BLOCK_SIZE_BITS) - 1) : SIZE_MAX;

namespace Tf {

// Allocation table
struct alloc_table {
    uintptr_t headg {0};
    uintptr_t tailg {0};
    uint64_t used {0};  // used bytes

    Tf::alloc_header_t *head() const { return headg ? (Tf::alloc_header_t *)((uintptr_t)this + headg) : nullptr; }
    Tf::alloc_header_t *tail() const { return tailg ? (Tf::alloc_header_t *)((uintptr_t)this + tailg) : nullptr; }
    void set_head(Tf::alloc_header_t *p) { headg = p ? (uintptr_t)p - (uintptr_t)this : 0; }
    void set_tail(Tf::alloc_header_t *p) { tailg = p ? (uintptr_t)p - (uintptr_t)this : 0; }
};

// Free bins
//  bins 0..63 : 32-byte steps  (size < 2048)
//  bins 64..  : 4 steps per power of two
constexpr int NUM_32B_BINS = 64;
constexpr int NUM_BINS = NUM_32B_BINS + (BLOCK_SIZE_BITS - 11) * 4;
constexpr int BIN_MAP_SIZE = (NUM_BINS + 63) / 64;  // = 4

// Program break header
struct program_break_header_t {
    uintptr_t startg {0};
    uintptr_t endg {0};
    uintptr_t currentg {0};
    uint64_t checksum {0};
    alloc_table at;
    uint64_t bin_map[BIN_MAP_SIZE] {0};  // bit set if the bin is not empty
    uintptr_t free_bin_offsets[NUM_BINS] {0};  // offset of the first free block of each bin from this header

    char *start() { return (char *)this + startg; }
    char *end() { return (char *)this + endg; }
    char *current() { return (char *)this + currentg; }
    Tf::alloc_header_t *alloc_head() { return at.head(); }
    Tf::alloc_header_t *alloc_tail() { return at.tail(); }
};


struct alloc_header_t {
    // Packed in 64 bits, not to enlarge the header of every block
    uint64_t rsv : 16 {CHECKDIGITS};
    uint64_t freed : 1 {0};
    uint64_t size : BLOCK_SIZE_BITS {0};
    uintptr_t nextg {0};
    uintptr_t prevg {0};

    alloc_header_t *next() const { return nextg ? (alloc_header_t *)((char *)this + nextg) : nullptr; }
    alloc_header_t *prev() const { return prevg ? (alloc_header_t *)((char *)this + prevg) : nullptr; }
    void set_next(alloc_header_t *p) { nextg = p ? (uintptr_t)p - (uintptr_t)this : 0; }
    void set_prev(alloc_header_t *p) { prevg = p ? (uintptr_t)p - (uintptr_t)this : 0; }
};

static_assert(sizeof(alloc_header_t) == sizeof(uint64_t) + sizeof(uintptr_t) * 2);

// Links of a free block, stored in the payload area of the block
struct free_links_t {
    uintptr_t nextg {0};  // offset from the program break header
    uintptr_t prevg {0};
};

} // namespace Tf

const Tf::alloc_header_t INIT_HEADER;

namespace {

inline int binIndex(size_t size)
{
    if (size < Tf::NUM_32B_BINS * 32) {
        return (int)(size >> 5);
    }
    int lg = (int)std::bit_width(size) - 1;  // floor(log2(size)) >= 11
    return Tf::NUM_32B_BINS + (lg - 11) * 4 + (int)((size >> (lg - 2)) & 3);
}

// Returns the links stored in the payload of the free block
inline Tf::free_links_t *freeLinks(Tf::alloc_header_t *block)
{
    return (Tf::free_links_t *)(block + 1);
}

inline Tf::alloc_header_t *fromOffset(Tf::program_break_header_t *pbh, uintptr_t g)
{
    return g ? (Tf::alloc_header_t *)((char *)pbh + g) : nullptr;
}

inline uintptr_t toOffset(Tf::program_break_header_t *pbh, Tf::alloc_header_t *block)
{
    return block ? (uintptr_t)block - (uintptr_t)pbh : 0;
}

// Returns the value to check the size and the format of the shared memory.
// Until 2.13.0, it didn't contain the version.
inline uint64_t formatChecksum(size_t size)
{
    return (uint64_t)size * (uint64_t)size + FORMAT_VERSION;
}

// Inserts the free block into its bin
void insertToBin(Tf::program_break_header_t *pbh, Tf::alloc_header_t *block)
{
    int idx = binIndex(block->size);
    auto *lk = freeLinks(block);
    lk->prevg = 0;
    lk->nextg = pbh->free_bin_offsets[idx];
    if (auto *head = fromOffset(pbh, pbh->free_bin_offsets[idx])) {
        freeLinks(head)->prevg = toOffset(pbh, block);
    }
    pbh->free_bin_offsets[idx] = toOffset(pbh, block);
    pbh->bin_map[idx >> 6] |= (1ULL << (idx & 63));
}

// Removes the free block from its bin
void removeFromBin(Tf::program_break_header_t *pbh, Tf::alloc_header_t *block)
{
    int idx = binIndex(block->size);
    auto *lk = freeLinks(block);
    if (auto *prev = fromOffset(pbh, lk->prevg)) {
        freeLinks(prev)->nextg = lk->nextg;
    } else {
        pbh->free_bin_offsets[idx] = lk->nextg;
        if (!lk->nextg) {
            pbh->bin_map[idx >> 6] &= ~(1ULL << (idx & 63));
        }
    }
    if (auto *next = fromOffset(pbh, lk->nextg)) {
        freeLinks(next)->prevg = lk->prevg;
    }
    lk->nextg = lk->prevg = 0;
}

// Returns the index of the first non-empty bin at or after idx, or -1
int findNonEmptyBin(const Tf::program_break_header_t *pbh, int idx)
{
    int w = idx >> 6;
    if (w >= Tf::BIN_MAP_SIZE) {
        return -1;
    }
    uint64_t bits = pbh->bin_map[w] & (~0ULL << (idx & 63));
    while (!bits) {
        if (++w >= Tf::BIN_MAP_SIZE) {
            return -1;
        }
        bits = pbh->bin_map[w];
    }
    return (w << 6) + std::countr_zero(bits);
}

}  // namespace


TSharedMemoryAllocator *TSharedMemoryAllocator::initialize(const QString &name, size_t size)
{
    auto *instance = new TSharedMemoryAllocator(name);

    if (!instance->_sharedMemory->create(size) || !instance->setbrk(true)) {
        delete instance;
        instance = nullptr;
    }
    return instance;
}


TSharedMemoryAllocator *TSharedMemoryAllocator::attach(const QString &name)
{
    auto *instance = new TSharedMemoryAllocator(name);

    if (!instance->_sharedMemory->attach() || !instance->setbrk(false)) {
        delete instance;
        instance = nullptr;
    }
    return instance;
}


void TSharedMemoryAllocator::unlink(const QString &name)
{
    TSharedMemory(name).unlink();
}


TSharedMemoryAllocator::TSharedMemoryAllocator(const QString &name) :
    _sharedMemory(new TSharedMemory(name))
{ }


TSharedMemoryAllocator::~TSharedMemoryAllocator()
{
    delete _sharedMemory;
}


// Changed the location of the program break
char *TSharedMemoryAllocator::sbrk(int64_t inc)
{
    if (!_pb_header) {
        errno = ENOMEM;
        return nullptr;
    }

    if (!_pb_header->current() || (inc > 0 && _pb_header->current() + inc > _pb_header->end())
        || (inc < 0 && _pb_header->current() + inc < _pb_header->start())) {
        errno = ENOMEM;
        return nullptr;
    }

    char *prev_break = _pb_header->current();
    _pb_header->currentg += inc;
    //tSystemDebug("sbrk: inc: {}, current: {:#x}", inc, _pb_header->current());
    return prev_break;
}


// Sets memory space
// Returns false if the memory has not been initialized by the creator yet, or
// it was created by a version of another format
bool TSharedMemoryAllocator::setbrk(bool initial)
{
    if (_pb_header) {
        return true;
    }

    if (_sharedMemory->dataSize() < sizeof(Tf::program_break_header_t)) {
        return false;
    }

    _pb_header = (Tf::program_break_header_t *)_sharedMemory->data();
    tSystemDebug("addr = {:#x}", (quint64)_sharedMemory->data());

    // Checks checksum
    uint64_t ck = formatChecksum(_sharedMemory->size());
    if (initial) {
        // new mmap
        reset();
    } else if (std::atomic_ref<uint64_t>(_pb_header->checksum).load(std::memory_order_acquire) != ck) {
        // Must not initialize it here, because the creator is doing it
        _pb_header = nullptr;
        return false;
    }
    tSystemDebug("checksum = {}", (qint64)_pb_header->checksum);

    _origin = _pb_header->start() + sizeof(Tf::alloc_header_t);
    return true;
}

// Releases all blocks; initializes the program break header
void TSharedMemoryAllocator::reset()
{
    static const Tf::program_break_header_t INIT_PB_HEADER;

    std::memcpy(_pb_header, &INIT_PB_HEADER, sizeof(Tf::program_break_header_t));
    _pb_header->startg = _pb_header->currentg = sizeof(Tf::program_break_header_t);
    _pb_header->endg = _sharedMemory->dataSize();  // end of the area data() points to
    // Must be the last, means that the memory has been initialized
    uint64_t ck = formatChecksum(_sharedMemory->size());
    std::atomic_ref<uint64_t>(_pb_header->checksum).store(ck, std::memory_order_release);
}


Tf::alloc_header_t *TSharedMemoryAllocator::free_block(size_t size)
{
    if (!_pb_header) {
        Q_ASSERT(0);
        return nullptr;
    }

    Tf::alloc_header_t *p = nullptr;
    int idx = binIndex(size);

    if (idx >= Tf::NUM_32B_BINS) {
        // Blocks in a large bin may be smaller than the requested size
        for (auto *cur = fromOffset(_pb_header, _pb_header->free_bin_offsets[idx]); cur; cur = fromOffset(_pb_header, freeLinks(cur)->nextg)) {
            if (cur->size >= size) {
                p = cur;
                break;
            }
        }
        idx++;
    }

    if (!p) {
        // Any block in the following bins is large enough
        idx = findNonEmptyBin(_pb_header, idx);
        if (idx < 0) {
            return nullptr;
        }
        p = fromOffset(_pb_header, _pb_header->free_bin_offsets[idx]);
    }

    removeFromBin(_pb_header, p);

    if (p->size - size > sizeof(Tf::alloc_header_t) * 10) {
        // If free space is more than 240 bytes
        if (auto *rest = divide(p, size)) {
            insertToBin(_pb_header, rest);
        }
    }

    return p;
}


/*!
  Returns the size of the memory block pointed to by \a ptr, or 0 if
  \a ptr does not point to a valid block. A reader without the lock may
  pass a stale pointer to a freed or reused block, so this never asserts
  and never reads outside the data area.
*/
size_t TSharedMemoryAllocator::allocSize(const void *ptr) const
{
    if (!_pb_header || !ptr) {
        return 0;
    }

    if ((const char *)ptr < _pb_header->start() + sizeof(Tf::alloc_header_t) || ptr >= _pb_header->end()) {
        return 0;
    }

    Tf::alloc_header_t *header = (Tf::alloc_header_t*)ptr - 1;

    // checks ptr
    if (header->rsv != CHECKDIGITS) {
        return 0;
    }

    // The block must be in the data area
    const size_t size = header->size;
    if (size > (size_t)(_pb_header->end() - (const char *)ptr)) {
        return 0;
    }
    return size;
}


Tf::alloc_header_t *TSharedMemoryAllocator::divide(Tf::alloc_header_t *block, size_t size)
{
    size_t d = size % 32;
    size += d ? 32 - d : 0;

    if (!block || block->size < size + sizeof(Tf::alloc_header_t)) {
        return nullptr;
    }

    auto *header = (Tf::alloc_header_t *)((char *)(block + 1) + size);
    std::memcpy(header, &INIT_HEADER, sizeof(INIT_HEADER));
    header->freed = 1;
    header->size = block->size - size - sizeof(Tf::alloc_header_t);
    header->set_prev(block);
    header->set_next(block->next());
    if (block->next()) {
        block->next()->set_prev(header);
    }

    block->set_next(header);
    block->size = size;
    return header;
}


Tf::alloc_header_t *TSharedMemoryAllocator::merge(Tf::alloc_header_t *block, Tf::alloc_header_t *next)
{
    if (!block || !next) {
        return block;
    }

    block->set_next(next->next());
    block->size += sizeof(Tf::alloc_header_t) + next->size;
    if (next->next()) {
        next->next()->set_prev(block);
    }
    return block;
}

// Frees the memory space
void TSharedMemoryAllocator::free(void *ptr)
{
    if (!_pb_header || !ptr || ptr == (void *)-1) {
        return;
    }

    if (ptr < _pb_header->start() || ptr >= _pb_header->end()) {
        errno = ENOMEM;
        Q_ASSERT(0);
        return;
    }

    Tf::alloc_header_t *header = (Tf::alloc_header_t*)ptr - 1;

    // checks ptr
    if (header->rsv != CHECKDIGITS) {
        errno = ENOMEM;
        Q_ASSERT(0);
        return;
    }

    if (header->freed) {
        // double free
        return;
    }

    // marks as free
    header->freed = 1;
    _pb_header->at.used -= sizeof(Tf::alloc_header_t) + header->size;

    // merges with the next block
    Tf::alloc_header_t *p = header->next();
    if (p && p->freed) {
        removeFromBin(_pb_header, p);
        if (p == _pb_header->alloc_tail()) {
            _pb_header->at.set_tail(header);
        }
        merge(header, p);
    }

    // merges with the previous block
    p = header->prev();
    if (p && p->freed) {
        removeFromBin(_pb_header, p);
        if (header == _pb_header->alloc_tail()) {
            _pb_header->at.set_tail(p);
        }
        merge(p, header);
        header = p;
    }

    if (header != _pb_header->alloc_tail()) {
        insertToBin(_pb_header, header);
        return;
    }

    // Releases the last block
    Tf::alloc_header_t *prev = header->prev();
    _pb_header->at.set_tail(prev);
    if (prev) {
        prev->set_next(nullptr);
    } else {
        _pb_header->at.set_head(nullptr);
    }
    TSharedMemoryAllocator::sbrk(0 - (int64_t)header->size - (int64_t)sizeof(Tf::alloc_header_t));
}

// Allocates size bytes and returns a pointer to the allocated memory
void *TSharedMemoryAllocator::malloc(size_t reqsize)
{
    if (!_pb_header || !reqsize) {
        return nullptr;
    }

    if (reqsize > MAX_BLOCK_SIZE - 31) {
        // too large for the block size after rounding up
        errno = ENOMEM;
        return nullptr;
    }

    // rounds up to 32bytes
    size_t size = reqsize;
    size_t d = size % 32;
    size += d ? 32 - d : 0;

    Tf::alloc_header_t *header = free_block(size);
    if (header) {
        // found a free block
        header->freed = 0;
        _pb_header->at.used += sizeof(Tf::alloc_header_t) + header->size;
        return (void *)(header + 1);
    }

    // get memory to fit
    void *block = TSharedMemoryAllocator::sbrk(sizeof(Tf::alloc_header_t) + size);

    if (!block) {
        return nullptr;
    }

    header = (Tf::alloc_header_t *)block;
    std::memcpy(header, &INIT_HEADER, sizeof(INIT_HEADER));
    header->size = size;
    header->set_prev(_pb_header->alloc_tail());
    _pb_header->at.used += sizeof(Tf::alloc_header_t) + header->size;

    if (!_pb_header->alloc_head()) {  // stack empty
        _pb_header->at.set_head(header);
    }

    if (_pb_header->alloc_tail()) {
        _pb_header->alloc_tail()->set_next(header);
    }

    _pb_header->at.set_tail(header);
    return (void *)(header + 1);
}

// Allocates memory for an array of 'num' elements of 'size' bytes
// each and returns a pointer to the allocated memory
void *TSharedMemoryAllocator::calloc(uint num, uint nsize)
{
    if (!num || !nsize) {
        return nullptr;
    }

    size_t size = (size_t)num * nsize;
    // check mul overflow
    if (nsize != size / num) {
        return nullptr;
    }

    void *ptr = TSharedMemoryAllocator::malloc(size);
    if (!ptr) {
        return nullptr;
    }

    std::memset(ptr, 0, size);  // zero clear
    return ptr;
}

// Changes the size of the memory block pointed to by 'ptr' to 'size' bytes.
void *TSharedMemoryAllocator::realloc(void *ptr, size_t size)
{
    if (!ptr || !size) {
        return nullptr;
    }

    Tf::alloc_header_t *header = (Tf::alloc_header_t*)ptr - 1;

    // checks ptr
    if (header->rsv != CHECKDIGITS) {
        errno = ENOMEM;
        return nullptr;
    }

    if (header->size >= size) {
        return ptr;
    }

    void *ret = TSharedMemoryAllocator::malloc(size);
    if (ret) {
        // relocate contents
        std::memcpy(ret, ptr, header->size);
        // free the old block
        TSharedMemoryAllocator::free(ptr);
    }
    return ret;
}


size_t TSharedMemoryAllocator::mapSize() const
{
    return _sharedMemory->size();
}


// Prints summary
void TSharedMemoryAllocator::summary() const
{
    if (!_pb_header) {
        Q_ASSERT(0);
        return;
    }

    tSystemDebug("-- memory block summary --");
    tSystemDebug("table info: blocks = {}, free = {}, used = {}", countBlocks(), countFreeBlocks(), (quint64)_pb_header->at.used);
}

// Debug function to print the entire link list
void TSharedMemoryAllocator::dump() const
{
    if (!_pb_header) {
        Q_ASSERT(0);
        return;
    }

    Tf::alloc_header_t *cur = _pb_header->alloc_head();

    tSystemDebug("-- memory block information --");
    tSystemDebug("table info: blocks = {}, free = {}, used = {}, free-size = {}, segment-size = {}", countBlocks(), countFreeBlocks(), (quint64)_pb_header->at.used, (quint64)sizeOfFreeBlocks(), (quint64)dataSegmentSize());
    tSystemDebug("block info: head = {:#x}, tail = {:#x}", (quint64)_pb_header->alloc_head(), (quint64)_pb_header->alloc_tail());
    while (cur) {
        tSystemDebug("addr = {:#x}, size = {}, freed = {}, next = {:#x}, prev = {:#x}",
            (quint64)cur, (quint64)cur->size, (int)cur->freed, (quint64)cur->next(), (quint64)cur->prev());
        cur = cur->next();
    }
}


int TSharedMemoryAllocator::countBlocks() const
{
    if (!_pb_header) {
        Q_ASSERT(0);
        return 0;
    }

    int counter = 0;
    Tf::alloc_header_t *cur = _pb_header->alloc_head();

    while (cur) {
        counter++;
        cur = cur->next();
    }
    return counter;
}


int TSharedMemoryAllocator::countFreeBlocks() const
{
    if (!_pb_header) {
        Q_ASSERT(0);
        return 0;
    }

    int counter = 0;
    Tf::alloc_header_t *cur = _pb_header->alloc_head();

    while (cur) {
        if (cur->freed) {
            counter++;
        }
        cur = cur->next();
    }
    return counter;
}


size_t TSharedMemoryAllocator::sizeOfFreeBlocks() const
{
    if (!_pb_header) {
        Q_ASSERT(0);
        return 0;
    }

    size_t size = 0;
    Tf::alloc_header_t *cur = _pb_header->alloc_head();

    while (cur) {
        if (cur->freed) {
            size += cur->size;
        }
        cur = cur->next();
    }
    return size;
}


size_t TSharedMemoryAllocator::dataSegmentSize() const
{
    if (!_pb_header) {
        Q_ASSERT(0);
        return 0;
    }

    return _pb_header->current() - _pb_header->start();
}


bool TSharedMemoryAllocator::lock()
{
    bool ret = _sharedMemory->lock();
    if (ret && ownerDied()) {
        reset();  // the blocks may be broken
    }
    return ret;
}


bool TSharedMemoryAllocator::ownerDied() const
{
    return _sharedMemory->ownerDied();
}


bool TSharedMemoryAllocator::unlock()
{
    return _sharedMemory->unlock();
}

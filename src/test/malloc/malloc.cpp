#include <TfTest/TfTest>
#include "tsharedmemoryallocator.h"
#include "tglobal.h"
#include <climits>
#include <fstream>
#include <string>


class TestMalloc : public QObject
{
    Q_OBJECT
    TSharedMemoryAllocator *_alloc {nullptr};

private slots:
    void initTestCase();
    void cleanupTestCase();
    void testAlloc1();
    void testAlloc2();
    void testAlloc3();
    void testAlloc4();
    void testAlloc5();
    void testAlloc6();
    void testAlloc7();
    void testAlloc8();
    void testReuse1();

    void bench();

    // Run after the others since a failure may break the allocator
    void testHugeSize();
    void testAllocWithinMapping();
    void testAttachAfterShrink();
    void testOver4GB();
};


void TestMalloc::initTestCase()
{
    _alloc = TSharedMemoryAllocator::initialize("alloctest.shm", 512 * 1024 * 1024);
}

void TestMalloc::cleanupTestCase()
{
    TSharedMemoryAllocator::unlink("alloctest.shm");
}

void TestMalloc::testAlloc1()
{
    void *p1 = _alloc->malloc(100);
    QVERIFY(p1);

    _alloc->free(p1);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}

void TestMalloc::testAlloc2()
{
    void *p1 = _alloc->malloc(100);
    QVERIFY(p1);
    void *p2 = _alloc->malloc(200);
    QVERIFY(p2);

    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    _alloc->free(p2);
    QCOMPARE(_alloc->countBlocks(), 1);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    _alloc->free(p1);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}

void TestMalloc::testAlloc3()
{
    void *p1 = _alloc->malloc(100);
    QVERIFY(p1);
    void *p2 = _alloc->malloc(200);
    QVERIFY(p2);

    _alloc->free(p1);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    _alloc->free(p2);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}

void TestMalloc::testAlloc4()
{
    void *p1 = _alloc->malloc(128);
    QVERIFY(p1);
    void *p2 = _alloc->malloc(224);
    QVERIFY(p2);
    void *p3 = _alloc->malloc(320);
    QVERIFY(p3);

    _alloc->free(p2);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 3);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    QCOMPARE(_alloc->sizeOfFreeBlocks(), 224U);
    _alloc->free(p1);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
#if defined(Q_PROCESSOR_X86_32) || defined(Q_PROCESSOR_ARM_32)
    QCOMPARE(_alloc->sizeOfFreeBlocks(), 224U + 16 + 128);
#else
    QCOMPARE(_alloc->sizeOfFreeBlocks(), 224U + 24 + 128);
#endif
    _alloc->free(p3);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}

void TestMalloc::testAlloc5()
{
    void *p1 = _alloc->malloc(100);
    QVERIFY(p1);
    void *p2 = _alloc->malloc(200);
    QVERIFY(p2);
    void *p3 = _alloc->malloc(300);
    QVERIFY(p3);

    _alloc->free(p1);
    QCOMPARE(_alloc->countBlocks(), 3);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    _alloc->free(p2);
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    _alloc->free(p3);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}

void TestMalloc::testAlloc6()
{
    void *p1 = _alloc->malloc(1024);
    void *p2 = _alloc->malloc(64);
    _alloc->free(p1);
    void *p3 = _alloc->malloc(32);

    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 3);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    _alloc->free(p3);
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    _alloc->free(p2);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}

void TestMalloc::testAlloc7()
{
    void *p1 = _alloc->malloc(1024);
    void *p2 = _alloc->malloc(70);
    void *p3 = _alloc->malloc(32);
    _alloc->free(p1);
    p1 = _alloc->malloc(980);
    QCOMPARE(_alloc->countBlocks(), 3);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    _alloc->free(p1);
    QCOMPARE(_alloc->countBlocks(), 3);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    _alloc->free(p2);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    p1 = _alloc->malloc(1024 + 70 + 1);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    _alloc->free(p1);
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    _alloc->free(p3);
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}

void TestMalloc::testAlloc8()
{
    void *p1 = _alloc->malloc(1024);
    void *p2 = _alloc->malloc(64);
    void *p3 = _alloc->malloc(32);
    void *p4 = _alloc->malloc(32);
    _alloc->free(p1);
    _alloc->free(p3);
    _alloc->free(p2);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
#if defined(Q_PROCESSOR_X86_32) || defined(Q_PROCESSOR_ARM_32)
    QCOMPARE(_alloc->sizeOfFreeBlocks(), 1024U + 16 + 64 + 16 + 32);
#else
    QCOMPARE(_alloc->sizeOfFreeBlocks(), 1024U + 24 + 64 + 24 + 32);
#endif
    _alloc->free(p4);
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}

void TestMalloc::testReuse1()
{
    void *p1 = _alloc->malloc(1000);
    QVERIFY(p1);
    void *p2 = _alloc->malloc(200);
    QVERIFY(p2);

    _alloc->free(p1);
    _alloc->dump();
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 1);
    void *p3 = _alloc->malloc(900);
    _alloc->dump();
    QCOMPARE(p1, p3);
    QCOMPARE(_alloc->countBlocks(), 2);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    _alloc->free(p3);
    _alloc->free(p2);
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->countFreeBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}


void TestMalloc::testHugeSize()
{
    // Rounding up the size must not overflow
    void *p1 = _alloc->malloc(0xFFFFFFF0);
    void *p2 = _alloc->malloc(UINT_MAX);
    _alloc->free(p1);
    _alloc->free(p2);
    QVERIFY(!p1);
    QVERIFY(!p2);
    QCOMPARE(_alloc->countBlocks(), 0);
    QCOMPARE(_alloc->dataSegmentSize(), 0U);
}


#ifdef Q_OS_LINUX
// Gets the address range of the mapping containing addr
static bool mappingRange(const void *addr, quintptr &begin, quintptr &end)
{
    std::ifstream maps("/proc/self/maps");
    std::string line;
    const quintptr a = (quintptr)addr;

    while (std::getline(maps, line)) {
        unsigned long long b = 0, e = 0;
        if (sscanf(line.c_str(), "%llx-%llx", &b, &e) == 2 && a >= b && a < e) {
            begin = b;
            end = e;
            return true;
        }
    }
    return false;
}
#endif


void TestMalloc::testAllocWithinMapping()
{
    //
    // Allocates memory until it is full; every block must be
    // inside the mapped area.
    //
#ifndef Q_OS_LINUX
    QSKIP("Linux only");
#else
    const QString name = "filltest.shm";
    auto *allocator = TSharedMemoryAllocator::initialize(name, 1024 * 1024);
    QVERIFY(allocator);

    quintptr mapBegin = 0, mapEnd = 0;
    QVERIFY(mappingRange(allocator->origin(), mapBegin, mapEnd));

    QList<void *> ptrs;
    quintptr maxEnd = 0;
    for (uint size = 64 * 1024; size >= 32; size /= 2) {
        while (void *p = allocator->malloc(size)) {
            ptrs << p;
            maxEnd = std::max(maxEnd, (quintptr)p + allocator->allocSize(p));
        }
    }

    for (auto *p : ptrs) {
        allocator->free(p);
    }
    int blocks = allocator->countBlocks();
    delete allocator;
    TSharedMemoryAllocator::unlink(name);

    QVERIFY(ptrs.count() > 0);
    QVERIFY2(maxEnd <= mapEnd, qPrintable(QString("exceeds the mapping by %1 bytes").arg(maxEnd - mapEnd)));
    QCOMPARE(blocks, 0);
#endif
}


void TestMalloc::testAttachAfterShrink()
{
    //
    // A shared memory file left by a previous run with larger size
    // must not break the data when another process attaches it.
    //
    const QString name = "shrinktest.shm";
    auto *prev = TSharedMemoryAllocator::initialize(name, 2 * 1024 * 1024);
    QVERIFY(prev);
    delete prev;  // the file remains (not unlinked)

    auto *creator = TSharedMemoryAllocator::initialize(name, 1024 * 1024);  // smaller size
    QVERIFY(creator);
    void *p = creator->malloc(100);
    QVERIFY(p);
    std::memset(p, 0x5A, 100);

    auto *other = TSharedMemoryAllocator::attach(name);
    QVERIFY(other);
    int blocksCreator = creator->countBlocks();
    int blocksOther = other->countBlocks();

    delete other;
    delete creator;
    TSharedMemoryAllocator::unlink(name);

    QCOMPARE(blocksOther, 1);  // must see the block allocated by the creator
    QCOMPARE(blocksCreator, 1);
}


void TestMalloc::testOver4GB()
{
    //
    // Free blocks merged into one of more than 4GB must keep the size.
    // Only the block headers are written, so little memory is used really.
    //
    if (sizeof(size_t) < 8) {
        QSKIP("64-bit only");
    }

    const QString name = "over4gtest.shm";
    constexpr quint64 GB = 1024ULL * 1024 * 1024;
    constexpr quint64 BLOCK = GB + GB / 2;
    constexpr quint64 HEADER = 24;

    auto *allocator = TSharedMemoryAllocator::initialize(name, 5 * GB);
    if (!allocator) {
        QSKIP("Shared memory of 5GB not available");
    }

    void *p1 = allocator->malloc(BLOCK);
    void *p2 = allocator->malloc(BLOCK);
    void *p3 = allocator->malloc(BLOCK);
    void *last = allocator->malloc(32);  // prevents the free blocks from being released
    const bool allocated = p1 && p2 && p3 && last;
    const quint64 segment = allocator->dataSegmentSize();

    allocator->free(p1);
    allocator->free(p3);
    allocator->free(p2);
    const int freeBlocks = allocator->countFreeBlocks();
    const quint64 freeSize = allocator->sizeOfFreeBlocks();

    // Reuses the merged block for a block of more than 4GB
    void *large = allocator->malloc(4 * GB + 32);
    const quint64 largeSize = allocator->allocSize(large);
    const quint64 restSize = allocator->sizeOfFreeBlocks();
    const quint64 segment2 = allocator->dataSegmentSize();

    allocator->free(large);
    allocator->free(last);
    const int blocks = allocator->countBlocks();

    delete allocator;
    TSharedMemoryAllocator::unlink(name);

    QVERIFY(allocated);
    QCOMPARE(freeBlocks, 1);
    QCOMPARE(freeSize, 3 * BLOCK + 2 * HEADER);
    QCOMPARE(large, p1);
    QCOMPARE(largeSize, 4 * GB + 32);
    QCOMPARE(restSize, freeSize - largeSize - HEADER);
    QCOMPARE(segment2, segment);
    QCOMPARE(blocks, 0);
}


void TestMalloc::bench()
{
    constexpr int NUM = 1024 * 16;
    void *ptr[NUM] = {nullptr};

    for (int i = 0; i < NUM / 2; i++) {
        ptr[i * 2] = _alloc->malloc(Tf::random(128, 1024));  // half & half
        QVERIFY(ptr[i * 2]);
    }

    QBENCHMARK {
        for (int i = 0; i < 10000; i++) {
            int d = Tf::random(0, NUM - 1);
            if (ptr[d]) {
                _alloc->free(ptr[d]);
                ptr[d] = nullptr;
            } else {
                ptr[d] = _alloc->malloc(Tf::random(128, 1024));
                QVERIFY(ptr[d]);
            }
        }
    }

    QVERIFY(_alloc->countBlocks() > 0);
    // cleanup
    for (int i = 0; i < NUM; i++) {
        _alloc->free(ptr[i]);
    }
    QCOMPARE(_alloc->countBlocks(), 0);
}


TF_TEST_MAIN(TestMalloc)
#include "malloc.moc"

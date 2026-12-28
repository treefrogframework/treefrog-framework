#pragma once
#include "tatomic.h"
#include "tatomicptr.h"
#include "tdeclexport.h"

class THazardPtrRecord;
class THazardObject;
class THazardRemoverThread;


class T_CORE_EXPORT THazardPtrManager {
public:
    ~THazardPtrManager();

    void setGarbageCollectionBufferSize(int size);
    static THazardPtrManager &instance();

private:
    void push(THazardPtrRecord *ptr);
    bool pop(THazardPtrRecord *ptr, THazardPtrRecord *prev);
    void push(THazardObject *obj);
    bool pop(THazardObject *ptr, THazardObject *prev);
    void gc();

    THazardPtrManager();  // constructor

    TAtomicPtr<THazardPtrRecord> _hprHead {nullptr};
    TAtomic<int> _hprCount {0};
    TAtomicPtr<THazardObject> _objHead {nullptr};
    TAtomic<int> _objCount {0};
    int _gcBufferSize {100};
    THazardRemoverThread *_removerThread {nullptr};

    friend class THazardPtr;
    friend class THazardObject;
    friend class THazardRemoverThread;

    T_DISABLE_COPY(THazardPtrManager)
    T_DISABLE_MOVE(THazardPtrManager)
};


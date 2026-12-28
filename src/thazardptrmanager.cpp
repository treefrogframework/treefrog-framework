#include "thazardptrmanager.h"
#include "thazardobject.h"
#include "thazardptr.h"
#include <QThread>
#include <QMutex>


class THazardRemoverThread : public QThread {
public:
    THazardRemoverThread() :
        QThread() { }

protected:
    void run();
};


void THazardRemoverThread::run()
{
    auto &hpm = THazardPtrManager::instance();
    //printf("I'm in.  obj-cnt:%d  hzp cnt:%d\n", hpm.objCount.load(), hpm.hprCount.load());

    for (;;) {
        int startObjCnt = hpm._objCount;
        int startHprCnt = hpm._hprCount;

        THazardObject *prevObj = nullptr;
        THazardObject *crtObj = hpm._objHead.load();
        THazardPtrRecord *hprhead = hpm._hprHead.load();

        while (crtObj) {
            THazardPtrRecord *hpr = hprhead;
            THazardPtrRecord *prevHpr = nullptr;
            const void *guardp = nullptr;
            bool mark;

            while (hpr) {
                guardp = hpr->hazptr.load(&mark);
                if (mark && guardp == nullptr) {  // unused pointer
                    if (Q_LIKELY(hpm.pop(hpr, prevHpr))) {
                        delete hpr;
                        hpr = prevHpr->next;
                        continue;
                    }
                }
                if (Q_UNLIKELY(crtObj == guardp)) {
                    break;
                }
                prevHpr = hpr;
                hpr = hpr->next;  // to next
            }

            if (crtObj != guardp && hpm.pop(crtObj, prevObj)) {
                delete crtObj;
                crtObj = prevObj->_next;
            } else {
                prevObj = crtObj;
                crtObj = crtObj->_next;
            }
        }

        if ((int)hpm._objCount <= startObjCnt || (int)hpm._hprCount <= startHprCnt) {
            break;
        }
    }
    //printf("I'm out  obj-cnt:%d  hzp cnt:%d\n", (int)hpm.objCount, (int)hpm.hprCount);
}


THazardPtrManager::THazardPtrManager() :
    _removerThread(new THazardRemoverThread{})
{
}


THazardPtrManager::~THazardPtrManager()
{
    _removerThread->wait();
    delete _removerThread;
}


void THazardPtrManager::setGarbageCollectionBufferSize(int size)
{
    _gcBufferSize = std::max(size, 100);
}


void THazardPtrManager::push(THazardPtrRecord *ptr)
{
    do {
        ptr->next = _hprHead.load();
    } while (!_hprHead.compareExchange(ptr->next, ptr));
    _hprCount++;
}


bool THazardPtrManager::pop(THazardPtrRecord *ptr, THazardPtrRecord *prev)
{
    if (Q_LIKELY(ptr && prev)) {
        prev->next = ptr->next;
        _hprCount--;
        return true;
    }
    return false;
}


void THazardPtrManager::push(THazardObject *obj)
{
    do {
        obj->_next = _objHead.load();
    } while (!_objHead.compareExchange(obj->_next, obj));
    _objCount++;

    // Limits objects
    for (;;) {
        int limit = std::max(_gcBufferSize, (int)_hprCount * 2);
        if ((int)_objCount < limit) {
            break;
        }
        gc();
    }
}


bool THazardPtrManager::pop(THazardObject *obj, THazardObject *prev)
{
    if (Q_LIKELY(obj && prev)) {
        prev->_next = obj->_next;
        _objCount--;
        return true;
    }
    return false;
}


void THazardPtrManager::gc()
{
    static QMutex mutex;

    if (mutex.tryLock()) {
        if (!_removerThread->isRunning()) {
            _removerThread->start();
        }
        mutex.unlock();
    }
}


THazardPtrManager &THazardPtrManager::instance()
{
    static THazardPtrManager hazardPtrManager;
    return hazardPtrManager;
}

#include "thazardptr.h"
#include "thazardptrmanager.h"


THazardPtr::THazardPtr() :
    _rec(new THazardPtrRecord{})
{
    THazardPtrManager::instance().push(_rec);
    THazardPtrManager::instance().gc();
}


THazardPtr::~THazardPtr()
{
    _rec->hazptr.store((THazardObject *)0x01);
    THazardPtrManager::instance().gc();
}


void THazardPtr::guard(THazardObject *ptr)
{
    _rec->hazptr.store(ptr);
}


void THazardPtr::clear()
{
    _rec->hazptr.store(nullptr);
}

#pragma once
#include "tdeclexport.h"
#include <QtGlobal>
#include <atomic>

namespace Tf {
inline void threadFence()
{
    atomic_thread_fence(std::memory_order_seq_cst);
}
}


template <class T>
class TAtomicPtr {
public:
    explicit TAtomicPtr(T *value = nullptr);
    TAtomicPtr(const TAtomicPtr<T> &other);
    ~TAtomicPtr() = default;

    operator T *() const;
    T *load(bool *mark = nullptr) const;
    void store(T *value);
    T *exchange(T *value);
    bool compareExchange(T *&expected, T *newValue);
    bool compareExchangeStrong(T *&expected, T *newValue);
    TAtomicPtr<T> &operator=(T *value);
    TAtomicPtr<T> &operator=(const TAtomicPtr<T> &other);

    void mark();
    void unmark();
    bool isMarked() const;

private:
    T *raw() const;
    std::atomic<quintptr> _atomicPtr {0};

    static constexpr quintptr MASK = 0x3;
    T_DISABLE_MOVE(TAtomicPtr)
};


template <class T>
inline TAtomicPtr<T>::TAtomicPtr(T *value) :
    _atomicPtr((quintptr)value)
{}


template <class T>
inline TAtomicPtr<T>::TAtomicPtr(const TAtomicPtr<T> &other) :
    _atomicPtr(other._atomicPtr.load())
{}


template <class T>
inline TAtomicPtr<T>::operator T *() const
{
    return load();
}


template <class T>
inline T *TAtomicPtr<T>::load(bool *mark) const
{
    quintptr ptr = _atomicPtr.load(std::memory_order_acquire);
    if (mark) {
        *mark = ptr & 0x1;
    }
    return (T *)(ptr & ~MASK);
}


template <class T>
inline T *TAtomicPtr<T>::raw() const
{
    return (T *)_atomicPtr.load(std::memory_order_acquire);
}


template <class T>
inline void TAtomicPtr<T>::store(T *value)
{
    _atomicPtr.store((quintptr)value, std::memory_order_release);
}


template <class T>
inline T *TAtomicPtr<T>::exchange(T *value)
{
    quintptr ptr = _atomicPtr.exchange((quintptr)value);
    return (T *)(ptr & ~MASK);
}


template <class T>
inline bool TAtomicPtr<T>::compareExchange(T *&expected, T *newValue)
{
    return _atomicPtr.compare_exchange_weak((quintptr &)expected, (quintptr)newValue);
}


template <class T>
inline bool TAtomicPtr<T>::compareExchangeStrong(T *&expected, T *newValue)
{
    return _atomicPtr.compare_exchange_strong((quintptr &)expected, (quintptr)newValue);
}


template <class T>
inline TAtomicPtr<T> &TAtomicPtr<T>::operator=(T *value)
{
    store(value);
    return *this;
}


template <class T>
inline TAtomicPtr<T> &TAtomicPtr<T>::operator=(const TAtomicPtr<T> &other)
{
    store(other.load());
    return *this;
}


template <class T>
inline void TAtomicPtr<T>::mark()
{
    for (;;) {
        T *ptr = load();
        if ((ptr & 0x1) || compareExchange(ptr, ptr | 0x1)) {
            break;
        }
    }
}


template <class T>
inline void TAtomicPtr<T>::unmark()
{
    for (;;) {
        T *ptr = load();
        if (!(ptr & 0x1) || compareExchange(ptr, ptr & ~0x1)) {
            break;
        }
    }
}


template <class T>
inline bool TAtomicPtr<T>::isMarked() const
{
    return load() & 0x1;
}

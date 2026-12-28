#pragma once
#include "tatomic.h"
#include "tatomicptr.h"
#include "thazardobject.h"
#include "thazardptr.h"
#include "tdeclexport.h"


namespace Tf {
T_CORE_EXPORT THazardPtr &hazardPtrForStack();
}


//
// Non-blocking move stack
//
template <class T>
class TStack {
private:
    struct Node : public THazardObject {
        T value;
        Node *next {nullptr};

        Node(T &&v) : value(std::move(v)) { }
        Node(const Node &) = delete;
        Node &operator=(const Node &) = delete;
        Node(Node &&) = delete;
        Node &operator=(Node &&) = delete;
    };
    TAtomicPtr<Node> _stkHead {nullptr};

    TAtomic<int> _counter {0};

public:
    TStack() = default;
    TStack(const TStack &) = delete;
    TStack &operator=(const TStack &) = delete;
    TStack(TStack &&) noexcept;
    TStack &operator=(TStack &&) = delete;

    void push(T val);
    std::optional<T> pop();
    int count() const { return _counter.load(); }
    int size() const { return _counter.load(); }
    bool empty() const { return _counter.load() == 0; }
};


template <class T>
inline TStack<T>::TStack(TStack &&other) noexcept
{
    _stkHead = other._stkHead;
    _counter.store(other._counter.load());
}


template <class T>
inline void TStack<T>::push(T val)
{
    auto *pnode = new Node(std::move(val));
    do {
        pnode->next = _stkHead.load();
    } while (!_stkHead.compareExchange(pnode->next, pnode));
    _counter++;
}


template <class T>
inline std::optional<T> TStack<T>::pop()
{
    std::optional<T> val;
    Node *pnode;

    while ((pnode = Tf::hazardPtrForStack().guard<Node>(&_stkHead))) {
        if (_stkHead.compareExchange(pnode, pnode->next)) {
            break;
        }
    }

    if (pnode) {
        _counter--;
        val = std::move(pnode->value);
        pnode->next = nullptr;
        pnode->deleteLater();
    }
    Tf::hazardPtrForStack().clear();
    return val;
}

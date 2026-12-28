#pragma once
#include "tatomic.h"
#include "tatomicptr.h"
#include "thazardobject.h"
#include "thazardptr.h"


namespace Tf {
T_CORE_EXPORT THazardPtr &hazardPtrForQueue();
}


//
// Non-blocking move queue
//
template <class T>
class TQueue {
private:
    struct Node : public THazardObject {
        T value;
        TAtomicPtr<Node> next;

        explicit Node(const T &v) : value{v} { }
        Node(Node &&) = delete;
        Node &operator=(const Node &) = delete;
        Node &operator=(Node &&) = delete;
    };

    TAtomicPtr<Node> _queHead {nullptr};
    TAtomicPtr<Node> _queTail {nullptr};
    TAtomic<int> _counter {0};

public:
    TQueue();
    void enqueue(T val);
    std::optional<T> dequeue();
    int count() const { return _counter.load(); }
    int size() const { return _counter.load(); }
    bool empty() const { return _counter.load() == 0; }

    T_DISABLE_COPY(TQueue)
    T_DISABLE_MOVE(TQueue)
};


template <class T>
inline TQueue<T>::TQueue()
{
    auto dummy = new Node(T());  // dummy node
    _queHead.store(dummy);
    _queTail.store(dummy);
}


template <class T>
inline void TQueue<T>::enqueue(T val)
{
    auto *newnode = new Node(std::move(val));
    for (;;) {
        Node *tail = _queTail.load();
        Node *next = tail->next.load();

        if (Q_UNLIKELY(tail != _queTail.load())) {
            continue;
        }

        if (next) {
            _queTail.compareExchange(tail, next);  // update _queTail
            continue;
        }

        if (tail->next.compareExchange(next, newnode)) {
            _counter++;
            _queTail.compareExchangeStrong(tail, newnode);
            break;
        }
    }
}


template <class T>
inline std::optional<T> TQueue<T>::dequeue()
{
    std::optional<T> val;
    Node *next;

    for (;;) {
        Node *head = _queHead.load();
        Node *tail = _queTail.load();
        next = Tf::hazardPtrForQueue().guard<Node>(&head->next);

        if (Q_UNLIKELY(head != _queHead.load())) {
            continue;
        }

        if (head == tail) {
            if (next) {
                _queTail.compareExchange(tail, next);  // update _queTail
            } else {
                // no item
                break;
            }
        } else {
            if (Q_UNLIKELY(!next)) {
                continue;
            }

            if (_queHead.compareExchange(head, next)) {
                val = std::move(next->value);
                head->deleteLater();  // gc
                _counter--;
                break;
            }
        }
    }
    Tf::hazardPtrForQueue().clear();
    return val;
}

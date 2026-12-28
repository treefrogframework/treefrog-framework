#pragma once
#include "turingserver.h"
#include "tfcore.h"
#include <TWebApplication>
#include <chrono>
#include <coroutine>
#include <functional>
#include <optional>
#include <thread>
#include <vector>
#include <queue>
#include <exception>
#include <mutex>
#include <cerrno>
#include <semaphore.h>


// Semaphore that wakes only one waiting thread per release. The release() of
// std::counting_semaphore in libstdc++ wakes all the waiting threads.
class TPosixSemaphore {
public:
    TPosixSemaphore() { sem_init(&_sem, 0, 0); }
    ~TPosixSemaphore() { sem_destroy(&_sem); }

    void acquire()
    {
        while (sem_wait(&_sem) < 0 && errno == EINTR) { }
    }

    void release(size_t count = 1)
    {
        for (size_t i = 0; i < count; i++) {
            sem_post(&_sem);
        }
    }

private:
    sem_t _sem;

    T_DISABLE_COPY(TPosixSemaphore)
    T_DISABLE_MOVE(TPosixSemaphore)
};


class ThreadPool
{
public:
    ~ThreadPool()
    {
        _stopping = true;
        _queueTaskCount.release(_workers.size());
        _workers.clear();
    }

    void setMaxThreadCount(size_t count)
    {
        _maxCount = std::max(count, (size_t)1);
        _workers.reserve(_maxCount);
    }

    // Stops the workers. The tasks in the queue are discarded. Returns false if
    // a running task did not finish in time.
    bool stop(int msecs)
    {
        {
            std::lock_guard locker {_mutexTasks};
            _stopping = true;
        }
        _queueTaskCount.release(_workers.size());

        const auto limit = std::chrono::steady_clock::now() + std::chrono::milliseconds(msecs);
        while (_runningCount > 0) {
            if (std::chrono::steady_clock::now() >= limit) {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        _workers.clear();  // Joins
        return true;
    }

    static ThreadPool &globalInstance()
    {
        static ThreadPool pool;
        return pool;
    }

    void start(std::function<void()> func)
    {
        if (_stopping.load(std::memory_order_relaxed)) {
            return;
        }

        std::unique_lock locker {_mutexTasks};  // Locks mutex

        _tasks.push(std::move(func));

        if (_tasks.size() > _idleCount && _workers.size() < _maxCount) {
            try {
                // Worker thread function
                _workers.emplace_back([this]() {
                    std::function<void()> task;

                    while (!_stopping.load(std::memory_order_relaxed)) {
                        _mutexTasks.lock();

                        if (_stopping.load(std::memory_order_relaxed)) {
                            _mutexTasks.unlock();
                            break;
                        }

                        if (_tasks.empty()) {
                            _idleCount++;
                            _mutexTasks.unlock();
                            _queueTaskCount.acquire();  // Waits for new task
                            _idleCount--;
                            continue;
                        } else {
                            task = std::move(_tasks.front());
                            _tasks.pop();
                            _runningCount++;
                        }

                        _mutexTasks.unlock();

                        // Executes
                        task();
                        _runningCount--;
                    }
                });
            } catch (...) {
                tSystemError("Thread create error  [{}:{}]", __FILE__, __LINE__);
                Tf::fatal("Thread create error  [{}:{}]", __FILE__, __LINE__);
            }
        }

        // Notifies after unlocking, otherwise the woken thread waits for the mutex again
        locker.unlock();
        _queueTaskCount.release();
    }

private:
    ThreadPool() = default;
    ThreadPool(const ThreadPool &) = delete;
    ThreadPool &operator=(const ThreadPool &) = delete;
    ThreadPool(ThreadPool &&) = delete;
    ThreadPool &operator=(ThreadPool &&) = delete;

private:
    size_t _maxCount {4};
    std::vector<std::jthread> _workers;
    std::queue<std::function<void()>> _tasks;  // A connection has one task at most
    std::mutex _mutexTasks;
    TPosixSemaphore _queueTaskCount;  // Queue task count
    std::atomic<size_t> _idleCount {0};
    std::atomic<int> _runningCount {0};
    std::atomic<bool> _stopping {false};
};


template<typename Func>
class TThreadPoolAwaiter : public TAwaitBase {
public:
    using FuncType = std::decay_t<Func>;
    using ReturnType = std::invoke_result_t<FuncType&>;
    using Result = std::conditional_t<std::is_void_v<ReturnType>, std::monostate, ReturnType>;

    TThreadPoolAwaiter(Func &&f) :
        _func(std::forward<Func>(f))
    {
        static std::once_flag once;

        std::call_once(once, []() {
            int num = Tf::app()->maxNumberOfThreadsPerAppServer();
            ThreadPool::globalInstance().setMaxThreadCount(num);
        });
    }

    ~TThreadPoolAwaiter() = default;

    bool await_ready() const noexcept { return false; }

    bool await_suspend(std::coroutine_handle<TUringTask::promise_type> handle)
    {
        _handle = handle;
        ThreadPool::globalInstance().start([this, handle] {
            try {
                if constexpr (std::is_void_v<ReturnType>) {
                    _func();
                } else {
                    Result res = _func();
                    if (!_resumedEarly) {
                        _result = std::move(res);
                    }
                }
            } catch (...) {
                if (_resumedEarly) {
                    tSystemError("Exception after resumed early  [{}:{}]", __FILE__, __LINE__);
                } else {
                    handle.promise().exptr = std::current_exception();
                }
            }

            // This object may be deleted as soon as the state is 'Finished' unless the coroutine is waiting
            if (!_resumedEarly || _state.exchange(State::Finished) == State::Waiting) {
                TUringServer::instance()->addResumeHandle(handle);
            }
        });
        return true;
    }

    Result await_resume()
    {
        if (_handle.promise().exptr) {
            // Clears it for the next awaiter of the coroutine
            std::rethrow_exception(std::exchange(_handle.promise().exptr, nullptr));
        }

        if constexpr (std::is_void_v<ReturnType>) {
            return std::monostate{};
        }
        return std::move(_result);
    }

    // Resumes the coroutine with 'result' before the function finishes. Must be called
    // once at most, by the function. The coroutine must wait for finished() after that.
    void resumeEarly(const Result &result)
    {
        _result = result;
        _resumedEarly = true;
        TUringServer::instance()->addResumeHandle(_handle);
    }

    bool isResumedEarly() const { return _resumedEarly; }

    // Waits for the end of the function after resumed early
    auto finished()
    {
        struct Awaiter {
            TThreadPoolAwaiter &parent;

            bool await_ready() const noexcept { return !parent._resumedEarly || parent._state == State::Finished; }
            bool await_suspend(std::coroutine_handle<TUringTask::promise_type>) noexcept
            {
                // Not suspend if it has finished in the meantime
                State expected = State::Running;
                return parent._state.compare_exchange_strong(expected, State::Waiting);
            }
            void await_resume() const noexcept { }
        };
        return Awaiter {*this};
    }

private:
    enum class State {
        Running,
        Waiting,  // The coroutine is waiting for the end
        Finished,
    };

    FuncType _func;
    Result _result;
    bool _resumedEarly {false};
    std::atomic<State> _state {State::Running};
};

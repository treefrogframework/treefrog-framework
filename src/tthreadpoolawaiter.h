#pragma once
#include "turingserver.h"
#include "tfcore.h"
#include <chrono>
#include <coroutine>
#include <functional>
#include <optional>
#include <thread>
#include <vector>
#include <queue>
#include <exception>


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

        std::lock_guard locker {_mutexTasks};  // Locks mutex

        _tasks.push(std::move(func));
        _queueTaskCount.release();  // Increments and notify when a task is added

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
                return;
            }
        }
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
    std::counting_semaphore<INT_MAX> _queueTaskCount {0};  // Queue task count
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
                    _result = _func();
                }
            } catch (...) {
                handle.promise().exptr = std::current_exception();
            }

            TUringServer::instance()->addResumeHandle(handle);
        });
        return true;
    }

    Result await_resume()
    {
        if (_handle.promise().exptr) {
            std::rethrow_exception(_handle.promise().exptr);
        }

        if constexpr (std::is_void_v<ReturnType>) {
            return std::monostate{};
        }
        return std::move(_result);
    }

private:
    FuncType _func;
    Result _result;
};

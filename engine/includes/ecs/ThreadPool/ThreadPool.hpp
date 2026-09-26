#pragma once
#include "SafeWorkList.hpp"
#include <condition_variable>
#include <mutex>
#include <atomic>
#include <thread>
#include <vector>

namespace threadpool {

class ThreadPool {

public:
    using task = SafeWorkList::task;
    ~ThreadPool();

    void run(size_t thread_count = 4);
    void stop();
    void wait_until_complete();
    bool is_running();

    void add_task(task);

    size_t get_busy_thread_number() const;
    size_t thread_count() const;

private:

    SafeWorkList _tasks;
    std::vector<std::thread> _threads;

    std::condition_variable _cv;
    std::mutex _mut;

    std::atomic<bool> _is_running{false};

    std::atomic_size_t _busy_thread = 0;

    void wait_for_task();
    SafeWorkList &get_list();


    class Worker {
    public:
        Worker(ThreadPool &pool);
        ~Worker() = default;
        void operator()();
    private:
        ThreadPool &_pool;
    };

};

}

#pragma once
#include "SafeWorkList.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace threadpool {

class ThreadPool {

public:
    using task = SafeWorkList::task;
    ~ThreadPool();

    void run();
    void stop();
    void wait_until_complete();
    bool is_running();

    void add_task(task);

    size_t get_busy_thread();
    size_t get_waiting_task();

private:

    SafeWorkList _tasks;
    std::vector<std::thread> _threads;

    std::condition_variable _cv;
    std::mutex _mut;

    bool _is_running;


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

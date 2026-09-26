
#include "ecs/ThreadPool/ThreadPool.hpp"
#include "ecs/ThreadPool/SafeWorkList.hpp"
#include <cstdio>
#include <mutex>

using Task = threadpool::ThreadPool::task;

threadpool::ThreadPool::~ThreadPool()
{
    printf("THREAPOOL : destroyed\n");
    this->stop();
}

void threadpool::ThreadPool::run(size_t thread_count)
{
    this->_is_running = true;

    for (size_t i = 0; i < thread_count; ++i) {
        this->_threads.emplace_back(Worker(*this));
    }
}

void threadpool::ThreadPool::add_task(Task t)
{
    {
        std::lock_guard<std::mutex> lock(this->_mut);
        this->_tasks.add_task(t);
    }
    this->_cv.notify_one();
}

void threadpool::ThreadPool::stop()
{
    printf("THREAPOOL : stopping\n");
    {
        std::lock_guard<std::mutex> lock(this->_mut);
        this->_is_running = false;
    }
    this->_cv.notify_all();
    for (auto &thread: this->_threads) {
        if(thread.joinable()) {
            thread.join();
        }
    }
}

void threadpool::ThreadPool::wait_until_complete()
{
    while (this->get_busy_thread_number() > 0 || !this->_tasks.empty()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

bool threadpool::ThreadPool::is_running()
{
    return  this->_is_running;
}

void threadpool::ThreadPool::wait_for_task()
{
    std::unique_lock<std::mutex>lck(this->_mut);
    _cv.wait(lck, [this] { return !this->_tasks.empty() || !this->_is_running; });
}

threadpool::SafeWorkList &threadpool::ThreadPool::get_list()
{
    return this->_tasks;
}

size_t threadpool::ThreadPool::get_busy_thread_number() const
{
    return this->_busy_thread.load();
}

size_t threadpool::ThreadPool::thread_count() const
{
    return this->_threads.size();
}

threadpool::ThreadPool::Worker::Worker(threadpool::ThreadPool &pool) :
    _pool(pool)
{}

void threadpool::ThreadPool::Worker::operator()(void)
{
    task t;

    while (this->_pool.is_running()) {
        _pool._busy_thread.fetch_add(1);
        if (_pool.get_list().try_get_task(t)) {
            t();
            _pool._busy_thread.fetch_sub(1);
        } else {
            _pool._busy_thread.fetch_sub(1);
            _pool.wait_for_task();
        }
    }
    printf("THREAD WORKER : the thread stopped\n");
}


#include "ecs/ThreadPool/ThreadPool.hpp"
#include "ecs/ThreadPool/SafeWorkList.hpp"
#include <mutex>

using Task = threadpool::ThreadPool::task;

threadpool::ThreadPool::~ThreadPool()
{
    this->stop();
}

void threadpool::ThreadPool::run()
{
    this->_is_running = true;

    for (size_t i = 0; i < 4; ++i) {
        this->_threads.emplace_back(Worker(*this));
    }
}

void threadpool::ThreadPool::add_task(Task t)
{
    this->_tasks.add_task(t);
    this->_cv.notify_one();
}

void threadpool::ThreadPool::stop()
{
    this->_is_running = false;
    this->_cv.notify_all();
    for (auto &thread: this->_threads) {
        if(thread.joinable()) {
            thread.join();
        }
    }
}

void threadpool::ThreadPool::wait_until_complete()
{
    while (!this->_tasks.empty()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    stop();
}

bool threadpool::ThreadPool::is_running()
{
    return  this->_is_running;
}

void threadpool::ThreadPool::wait_for_task()
{
    std::unique_lock<std::mutex>lck(this->_mut);
    _cv.wait(lck);
}

threadpool::SafeWorkList &threadpool::ThreadPool::get_list()
{
    return this->_tasks;
}

threadpool::ThreadPool::Worker::Worker(threadpool::ThreadPool &pool) :
    _pool(pool)
{}

void threadpool::ThreadPool::Worker::operator()(void)
{
    task t;

    while (this->_pool.is_running()) {
        if (_pool.get_list().try_get_task(t)) {
            t();
        } else {
            _pool.wait_for_task();
        }
    }
}

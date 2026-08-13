#include "ecs/ThreadPool/SafeWorkList.hpp"
#include <mutex>

using Task = threadpool::SafeWorkList::task;

void threadpool::SafeWorkList::add_task(Task task)
{
    std::scoped_lock<std::mutex>lock(this->_list_mutex);
    this->_content.push_back(task);
}

bool threadpool::SafeWorkList::try_get_task(Task &task)
{
    std::scoped_lock<std::mutex>lock(this->_list_mutex);
    if (this->_content.empty()) {
        return false;
    }
    task = this->_content.front();
    this->_content.pop_front();
    return true;
}

bool threadpool::SafeWorkList::empty(void) const
{
    std::scoped_lock<std::mutex>lock(this->_list_mutex);
    return this->_content.empty();
}

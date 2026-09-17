#pragma once

#include <functional>
#include <list>
#include <mutex>

namespace threadpool {

class SafeWorkList
{
public:
    using task = std::function<void()>;

    ~SafeWorkList(void) = default;

    void add_task(task t);
    bool try_get_task(task &t);
    bool empty(void) const;

private:
    mutable std::mutex _list_mutex;
    std::list<task> _content;
};

}

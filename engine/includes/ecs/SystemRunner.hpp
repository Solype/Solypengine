#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <unordered_map>
#include "ecs/SystemCategory.hpp"
#include "ecs/SystemManager.hpp"
#include "ecs/SystemProfiler.hpp"
#include "ecs/ThreadPool/ThreadPool.hpp"

namespace ecs {

class Command;
class SystemContext;
class ISystem;

struct SysParameter {
    float dt;
    SystemContext& sys_con;
    Command& command;
};

class SystemRunner {
public:
    SystemRunner(SystemManager& manager, SystemProfiler& profiler);

    void run(float dt, SystemContext& sys_con, Command& command);

    // Runs every enabled system of the given category sequentially, in
    // registration order, on the calling thread — never dispatched to the
    // thread pool. Used for categories that cannot run concurrently or
    // off-thread (e.g. Graphics, which is bound to the thread that owns
    // the rendering context, or Startup, run once before the main loop).
    // `owner`: only that owner's systems (see registry::begin_owner).
    void run_sequential(SystemCategory category, float dt, SystemContext& sys_con, Command& command,
        std::string const* owner = nullptr);

private:
    bool is_node_active(SystemManager::NodeRef const& ref) const;
    bool is_game_node(SystemManager::NodeRef const& ref) const;
    std::size_t count_active_deps(SystemManager::NodeRef const& node) const;

    void init_counters();

    void execute_node(SystemManager::NodeRef const& node, SysParameter& params);
    void finish_system(ISystem* sys, SysParameter& params);
    void notify_relying(std::vector<SystemManager::NodeRef> const& relying, SysParameter& params);
    void decrease_dep(SystemManager::NodeRef const& node, SysParameter& params);

    void signal_node_done();

    // Runs one system, timing it for the profiler when that's active.
    void run_system(ISystem& system, SystemCategory category, SysParameter& params);

    SystemManager& _manager;
    SystemProfiler& _profiler;
    threadpool::ThreadPool _threadpool;

    std::unordered_map<SystemManager::NodeRef, std::size_t> _dep_counter_ref; // référence, recalculée seulement si dirty
    std::unordered_map<SystemManager::NodeRef, std::size_t> _dep_counter;     // compteurs vivants de la frame courante
    std::mutex _dep_counter_mutex;

    std::atomic<std::size_t> _pending_count{0};
    std::mutex _completion_mutex;
    std::condition_variable _completion_cv;
};

} // namespace ecs

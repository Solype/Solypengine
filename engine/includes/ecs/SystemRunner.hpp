#pragma once

#include <cstddef>
#include <list>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "ecs/Command.hpp"
#include "ecs/SystemManager.hpp"
#include "ecs/ThreadPool/ThreadPool.hpp"

namespace ecs {

class SystemRunner {
public:
    explicit SystemRunner(SystemManager& manager);
    ~SystemRunner() = default;

    void run(float dt, SystemContext& sys_con, Command &command);

private:

    struct SysParameter {
      float dt;
      SystemContext &sys_con;
      Command &command;
    };

    void execute_node(SystemManager::NodeRef const& node, struct SysParameter &params);
    void finish_system(ISystem* sys, struct SysParameter &params);
    void notify_relying(std::vector<SystemManager::NodeRef> const& relying, struct SysParameter &params);
    void decrease_dep(SystemManager::NodeRef const &node, struct SysParameter &params);

    bool is_node_active(SystemManager::NodeRef const& ref) const;

    std::size_t count_active_deps(SystemManager::NodeRef const& node) const;

    SystemManager& _manager;

    std::mutex _dep_counter_mutex;
    std::unordered_map<SystemManager::NodeRef, std::size_t> _dep_counter;      // remaining dependancies
    std::mutex _grpmem_mutex;
    std::unordered_map<std::string, std::size_t> _group_members_remaining;      // remaining members


    // --- CACHE --- //
    void init_counters();      // do nothing if not dirty
    void mark_dirty();          // to call when the manager is changed


    std::unordered_map<SystemManager::NodeRef, std::size_t> _dep_counter_ref; // ref, cached
    std::unordered_map<std::string, std::size_t> _group_members_ref;          // ref, cached
    bool _dirty = true;

    std::mutex _ready_mut;
    std::list<SystemManager::NodeRef> _ready;

    threadpool::ThreadPool _threadpool;
};

} // namespace ecs

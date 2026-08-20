#include "ecs/SystemRunner.hpp"
#include "ecs/Command.hpp"
#include "ecs/ISystem.hpp"
#include "ecs/SystemManager.hpp"
#include <cstddef>
#include <mutex>
#include <unordered_map>
#include <variant>

namespace ecs {

SystemRunner::SystemRunner(SystemManager& manager)
    : _manager(manager)
{
    _threadpool.run();
}

bool SystemRunner::is_node_active(SystemManager::NodeRef const& ref) const
{
    if (auto sys = std::get_if<ISystem*>(&ref.node)) {
        auto const& info = _manager._system_info.at(*sys);
        if (!info.is_enabled)
            return false;
        if (info.groupname && !_manager.is_group_enabled(*info.groupname))
            return false;
        return true;
    }
    return _manager.is_group_enabled(std::get<std::string>(ref.node));
}

std::size_t SystemRunner::count_active_deps(SystemManager::NodeRef const& node) const
{
    std::size_t count = 0;

    if (auto sys = std::get_if<ISystem*>(&node.node)) {
        auto const& info = _manager._system_info.at(*sys);
        for (auto const& dep : info.depends_on)
            if (is_node_active(dep))
                ++count;
        if (info.groupname) // implicit dependency with the group
            ++count;
    } else {
        auto const& info = _manager._group_infos.at(std::get<std::string>(node.node));
        for (auto const& dep : info.depends_on)
            if (is_node_active(dep))
                ++count;
    }
    return count;
}


void SystemRunner::notify_relying(std::vector<SystemManager::NodeRef> const& relying,
    struct SysParameter &params)
{
    for (auto const& target : relying)
    {
        if (!is_node_active(target))
            continue;
        decrease_dep(target, params);
    }
}

void SystemRunner::decrease_dep(SystemManager::NodeRef const &node, struct SysParameter &params)
{
    bool must_push_to_stack = false;
    {
        std::scoped_lock<std::mutex> lock(this->_dep_counter_mutex);
        size_t &count = this->_dep_counter.at(node);
        if (count > 0 && --count == 0ul){
            must_push_to_stack = true;
        }
    }
    if (must_push_to_stack) {
        this->_threadpool.add_task([this, &node, &params](){
            this->execute_node(node, params);
        });
        // std::scoped_lock<std::mutex> lock(this->_ready_mut);
        // this->_ready.push_front(node);
    }
}

void SystemRunner::execute_node(SystemManager::NodeRef const& node, struct SysParameter &params)
{
    if (auto sys = std::get_if<ISystem*>(&node.node)) {
        (*sys)->run(params.dt, params.sys_con, params.command);
        finish_system(*sys, params);
        return;
    }

    auto const& name = std::get<std::string>(node.node);
    auto const& info = this->_manager._group_infos.at(name);

    bool hasActiveMember = false;
    for (ISystem* sys : info.systems)
    {
        SystemManager::NodeRef sys_node{ .node = sys };
        if (!is_node_active(sys_node))
            continue;
        hasActiveMember = true;
        decrease_dep(sys_node, params);
    }

    if (!hasActiveMember) // groupe vide/inactif : considéré fini immédiatement
        notify_relying(info.relying, params);
}

void SystemRunner::finish_system(ISystem* sys, struct SysParameter &params)
{
    auto const& info = _manager._system_info.at(sys);

    notify_relying(info.relying, params);

    if (info.groupname) {
        size_t& remaining = this->_group_members_remaining.at(*info.groupname);
        if (remaining > 0 && --remaining == 0ul)
        {
            auto const& grpInfo = _manager._group_infos.at(*info.groupname);
            notify_relying(grpInfo.relying, params);
        }
    }
}

void SystemRunner::mark_dirty()
{
    _dirty = true;
}

void SystemRunner::init_counters()
{
    if (!_dirty)
        return;

    _dep_counter_ref.clear();
    _group_members_ref.clear();

    for (auto const& [sys, info] : _manager._system_info) {
        SystemManager::NodeRef ref{ .node = sys };
        if (!is_node_active(ref))
            continue;
        _dep_counter_ref.emplace(ref, count_active_deps(ref));
    }

    for (auto const& [name, info] : _manager._group_infos) {
        SystemManager::NodeRef ref{ .node = name };
        if (!is_node_active(ref))
            continue;
        _dep_counter_ref.emplace(ref, count_active_deps(ref));

        std::size_t members = 0;
        for (ISystem* memberSys : info.systems)
            if (is_node_active(SystemManager::NodeRef{ .node = memberSys }))
                ++members;
        _group_members_ref.emplace(name, members);
    }

    _dirty = false;
}

void SystemRunner::run(float dt, SystemContext& sys_con, Command &command)
{
    init_counters();

    struct SysParameter params = SysParameter{ .dt = dt, .sys_con = sys_con,  .command = command };

    _dep_counter = _dep_counter_ref;
    _group_members_remaining = _group_members_ref;

    {
        std::scoped_lock<std::mutex> lock(this->_ready_mut);
        this->_ready.clear();
        for (auto const& ref : this->_manager._independant_elems) {

            if (this->is_node_active(ref)) {
                // this->_ready.push_front(ref);
                this->_threadpool.add_task([this, &ref, &params](){
                    this->execute_node(ref, params);
                });
            }
        }
    }


    // while (!_ready.empty())
    // {
    //     SystemManager::NodeRef node = _ready.back();
    //     this->_ready.pop_back();
    //     this->execute_node(node, params);
    // }
}

}

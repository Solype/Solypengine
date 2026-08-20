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
{}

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


void SystemRunner::notify_relying(std::vector<SystemManager::NodeRef> const& relying)
{
    for (auto const& target : relying)
    {
        if (!is_node_active(target))
            continue;
        decrease_dep(target);
    }
}

void SystemRunner::decrease_dep(SystemManager::NodeRef const &node)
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
        std::scoped_lock<std::mutex> lock(this->_ready_mut);
        this->_ready.push_front(node);
    }
}

void SystemRunner::execute_node(SystemManager::NodeRef const& node, float dt, SystemContext& sys_con, Command &command)
{
    if (auto sys = std::get_if<ISystem*>(&node.node)) {
        (*sys)->run(dt, sys_con, command);
        finish_system(*sys);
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
        decrease_dep(sys_node);
    }

    if (!hasActiveMember) // groupe vide/inactif : considéré fini immédiatement
        notify_relying(info.relying);
}

void SystemRunner::finish_system(ISystem* sys)
{
    auto const& info = _manager._system_info.at(sys);

    notify_relying(info.relying);

    if (info.groupname) {
        size_t& remaining = this->_group_members_remaining.at(*info.groupname);
        if (remaining > 0 && --remaining == 0ul)
        {
            auto const& grpInfo = _manager._group_infos.at(*info.groupname);
            notify_relying(grpInfo.relying);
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
        return; // nothing to compute, the config did not changed since the last computation

    _dep_counter_ref.clear();
    _group_members_ref.clear();

    for (auto const& [sys, info] : _manager._system_info)
    {
        SystemManager::NodeRef ref{ .node = sys };
        if (!is_node_active(ref))
            continue;
        _dep_counter_ref.emplace(ref, count_active_deps(ref));
    }

    for (auto const& [name, info] : _manager._group_infos)
    {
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

    _dep_counter = _dep_counter_ref;
    _group_members_remaining = _group_members_ref;

    {
        std::scoped_lock<std::mutex> lock(this->_ready_mut);
        this->_ready.clear();
        for (auto const& ref : this->_manager._independant_elems)
            if (this->is_node_active(ref))
                this->_ready.push_front(ref);
    }


    while (!_ready.empty())
    {
        SystemManager::NodeRef node = _ready.back();
        this->_ready.pop_back();
        this->execute_node(node, dt, sys_con, command);
    }
}

}

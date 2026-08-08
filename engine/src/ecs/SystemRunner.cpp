#include "ecs/SystemRunner.hpp"
#include "ecs/ISystem.hpp"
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
        if (info.groupname) // dépendance implicite envers le démarrage du groupe
            ++count;
    } else {
        auto const& info = _manager._group_infos.at(std::get<std::string>(node.node));
        for (auto const& dep : info.depends_on)
            if (is_node_active(dep))
                ++count;
    }

    return count;
}

std::size_t& SystemRunner::get_or_init_counter(SystemManager::NodeRef const& node)
{
    auto it = _depCounter.find(node);
    if (it != _depCounter.end())
        return it->second;

    auto [inserted, _] = _depCounter.emplace(node, count_active_deps(node));
    return inserted->second;
}

std::size_t& SystemRunner::group_members_remaining(std::string const& name)
{
    auto it = _groupMembersRemaining.find(name);
    if (it != _groupMembersRemaining.end())
        return it->second;

    std::size_t members = 0;
    auto const& info = _manager._group_infos.at(name);
    for (ISystem* sys : info.systems)
        if (is_node_active(SystemManager::NodeRef{ .node = sys }))
            ++members;

    auto [inserted, ok] = _groupMembersRemaining.emplace(name, members);
    return inserted->second;
}

void SystemRunner::notify_relying(std::vector<SystemManager::NodeRef> const& relying)
{
    for (auto const& target : relying)
    {
        if (!is_node_active(target))
            continue;

        std::size_t& count = get_or_init_counter(target); // initialise à la volée si pas encore vu
        if (count > 0 && --count == 0) {
            _ready.push_front(target);
        }
    }
}

void SystemRunner::execute_node(SystemManager::NodeRef const& node, float dt, SystemContext& sys_con)
{
    if (auto sys = std::get_if<ISystem*>(&node.node)) {
        (*sys)->run(dt, sys_con);
        finish_system(*sys);
        return;
    }

    auto const& name = std::get<std::string>(node.node);
    auto const& info = _manager._group_infos.at(name);

    bool hasActiveMember = false;
    for (ISystem* sys : info.systems)
    {
        SystemManager::NodeRef sysRef{ .node = sys };
        if (!is_node_active(sysRef))
            continue;
        hasActiveMember = true;

        std::size_t& count = get_or_init_counter(sysRef);
        if (count > 0 && --count == 0)
            _ready.push_front(sysRef);
    }

    if (!hasActiveMember) // groupe vide/inactif : considéré fini immédiatement
        notify_relying(info.relying);
}

void SystemRunner::finish_system(ISystem* sys)
{
    auto const& info = _manager._system_info.at(sys);

    notify_relying(info.relying);

    if (info.groupname) {
        std::size_t& remaining = group_members_remaining(*info.groupname);
        if (remaining > 0 && --remaining == 0)
        {
            auto const& grpInfo = _manager._group_infos.at(*info.groupname);
            notify_relying(grpInfo.relying);
        }
    }
}

void SystemRunner::run(float dt, SystemContext& sys_con)
{
    _depCounter.clear();
    _groupMembersRemaining.clear();
    _ready.clear();

    // Seed initial : uniquement les nœuds sans dépendance (racines).
    // Leur compteur est implicitement 0 -- pas besoin de le calculer,
    // count_active_deps() le confirmerait de toute façon.
    for (auto const& ref : _manager._independant_elems)
        if (is_node_active(ref))
            _ready.push_front(ref);

    while (!_ready.empty()) {
        SystemManager::NodeRef node = _ready.back();
        _ready.pop_back();
        execute_node(node, dt, sys_con);
    }
}

}

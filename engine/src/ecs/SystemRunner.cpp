#include "ecs/SystemRunner.hpp"
#include "ecs/Command.hpp"
#include "ecs/ISystem.hpp"
#include "ecs/SystemManager.hpp"

namespace ecs {

SystemRunner::SystemRunner(SystemManager& manager, SystemProfiler& profiler)
    : _manager(manager), _profiler(profiler)
{
    _threadpool.run();
}

bool SystemRunner::is_node_active(SystemManager::NodeRef const& ref) const
{
    return _manager._system_info.at(ref.node).is_enabled;
}

bool SystemRunner::is_game_node(SystemManager::NodeRef const& ref) const
{
    return is_node_active(ref) && _manager._system_info.at(ref.node).category == SystemCategory::Game;
}

std::size_t SystemRunner::count_active_deps(SystemManager::NodeRef const& node) const
{
    std::size_t count = 0;
    auto const& info = _manager._system_info.at(node.node);

    for (auto const& dep : info.depends_on)
        if (is_node_active(dep))
            ++count;
    for (auto const& dep : info.auto_depends_on)
        if (is_node_active(dep))
            ++count;

    return count;
}

void SystemRunner::init_counters()
{
    if (!_manager.consume_dirty())
        return;

    _dep_counter_ref.clear();
    _dep_counter_ref.reserve(_manager._system_info.size());

    for (auto const& [sys, info] : _manager._system_info)
    {
        SystemManager::NodeRef ref{ .node = sys };
        if (!is_game_node(ref))
            continue;
        _dep_counter_ref.emplace(ref, count_active_deps(ref));
    }
}

void SystemRunner::signal_node_done()
{
    if (_pending_count.fetch_sub(1) == 1) {
        std::lock_guard<std::mutex> lock(_completion_mutex);
        _completion_cv.notify_one();
    }
}

void SystemRunner::decrease_dep(SystemManager::NodeRef const& node, SysParameter& params)
{
    bool ready;
    {
        std::scoped_lock<std::mutex> lock(_dep_counter_mutex);
        std::size_t& count = _dep_counter.at(node);
        ready = (count > 0 && --count == 0);
    }

    if (ready) {
        _threadpool.add_task([this, node, &params]() {
            execute_node(node, params);
        });
    }
}

void SystemRunner::notify_relying(std::vector<SystemManager::NodeRef> const& relying, SysParameter& params)
{
    for (auto const& target : relying) {
        if (is_node_active(target)) {
            decrease_dep(target, params);
        }
    }
}

void SystemRunner::finish_system(ISystem* sys, SysParameter& params)
{
    auto const& info = _manager._system_info.at(sys);
    notify_relying(info.relying, params);
}

void SystemRunner::run_system(ISystem& system, SystemCategory category, SysParameter& params)
{
    if (!_profiler.active()) {
        system.run(params.dt, params.sys_con, params.command);
        return;
    }
    auto const start = SystemProfiler::Clock::now();
    system.run(params.dt, params.sys_con, params.command);
    _profiler.record_system(system, category, SystemProfiler::Clock::now() - start);
}

void SystemRunner::execute_node(SystemManager::NodeRef const& node, SysParameter& params)
{
    run_system(*node.node, SystemCategory::Game, params);
    finish_system(node.node, params);
    signal_node_done(); // toujours en dernier : garantit que la cascade a bien été soumise avant de signaler
}

void SystemRunner::run(float dt, SystemContext& sys_con, Command& command)
{
    init_counters();

    SysParameter params{ .dt = dt, .sys_con = sys_con, .command = command };

    _dep_counter = _dep_counter_ref;

    std::size_t total_active = _dep_counter.size();
    if (total_active == 0)
        return;

    _pending_count = total_active;

    for (auto const& ref : _manager._independant_elems)
        if (is_game_node(ref))
            _threadpool.add_task([this, ref, &params]() {
                execute_node(ref, params);
            });

    std::unique_lock<std::mutex> lock(_completion_mutex);
    _completion_cv.wait(lock, [this]() { return _pending_count == 0; });
}

void SystemRunner::run_sequential(SystemCategory category, float dt, SystemContext& sys_con, Command& command,
    std::string const* owner)
{
    SysParameter params{ .dt = dt, .sys_con = sys_con, .command = command };

    for (auto const& sys : _manager._all_systems)
    {
        ISystem* raw = sys.get();
        auto const& info = _manager._system_info.at(raw);

        if (info.category != category || !info.is_enabled || (owner && info.owner != *owner))
            continue;

        // Startup/Shutdown run once: nothing to average.
        if (category == SystemCategory::Input || category == SystemCategory::Update || category == SystemCategory::Graphics)
            run_system(*raw, category, params);
        else
            raw->run(params.dt, params.sys_con, params.command);
    }
}

} // namespace ecs

#include "ecs/Registry.hpp"
#include "ecs/Entity.hpp"
#include "ecs/SystemContext.hpp"
#include "ecs/SystemManager.hpp"
#include <cstddef>
#include <cstdio>
#include <atomic>
#include <mutex>

using SysId = ecs::SystemManager::SystemId;

ecs::registry::registry() :
    _runner(_systems, _profiler)
{
}

ecs::entity ecs::registry::create_entity()
{
    if (this->_unused_entities.empty())
        return entity(this->_total_entity_count.fetch_add(1));

    std::size_t id = *this->_unused_entities.begin();
    this->_unused_entities.erase(this->_unused_entities.begin());
    // Freed ids are always below _is_free.size() (delete_entity grows it).
    std::atomic_ref<std::uint8_t>(this->_is_free[id]).store(0, std::memory_order_release);
    return this->entity_from_index(id);
}

ecs::entity ecs::registry::reserve_entity()
{
    std::lock_guard<std::mutex>lock(this->_entity_stack_mutex);
    auto e = create_entity();
    return e;
}

ecs::entity ecs::registry::entity_from_index(std::size_t idx)
{
    return entity(idx);
}

void ecs::registry::delete_entity(entity const &e)
{
    for (auto &destructor : this->_destructors) {
        destructor.second(*this, e);
    }
    this->_unused_entities.insert(e);
    if (this->_is_free.size() < this->_total_entity_count)
        this->_is_free.resize(this->_total_entity_count, 0);
    if (e < this->_is_free.size())
        std::atomic_ref<std::uint8_t>(this->_is_free[e]).store(1, std::memory_order_release);
}

void ecs::registry::set_slot(std::vector<void *> &slots, std::size_t id, void *value)
{
    if (id >= slots.size())
        slots.resize(id + 1, nullptr);
    slots[id] = value;
}


ecs::SystemManager &ecs::registry::systems(void)
{
    return _systems;
}

void ecs::registry::run_startup_systems()
{
    SystemContext syscon(*this);
    Command command(*this);

    _runner.run_sequential(ecs::SystemCategory::Startup, 0.f, syscon, command);
    command.flush();
}

void ecs::registry::run_phase(SystemCategory category, float delta_time, SystemProfiler::Phase phase,
                              std::vector<std::function<void()>> const *resetters)
{
    SystemContext syscon(*this);
    Command command(*this);
    bool const profiling = _profiler.active();
    auto const start = profiling ? SystemProfiler::Clock::now() : SystemProfiler::Clock::time_point{};

    if (category == SystemCategory::Game)
        _runner.run(delta_time, syscon, command);
    else
        _runner.run_sequential(category, delta_time, syscon, command);

    if (profiling) {
        auto const ran = SystemProfiler::Clock::now();
        _profiler.record_phase(phase, ran - start);
        if (resetters)
            reset_events(*resetters);
        command.flush();
        _profiler.record_phase(SystemProfiler::Phase::Flush, SystemProfiler::Clock::now() - ran);
        return;
    }
    if (resetters)
        reset_events(*resetters);
    command.flush();
}

void ecs::registry::run_input_systems(float delta_time)
{
    run_phase(SystemCategory::Input, delta_time, SystemProfiler::Phase::Input, nullptr);
}

void ecs::registry::run_tick(float delta_time)
{
    run_phase(SystemCategory::Game, delta_time, SystemProfiler::Phase::Game, &_tick_event_resetters);
}

void ecs::registry::run_update_systems(float delta_time)
{
    run_phase(SystemCategory::Update, delta_time, SystemProfiler::Phase::Update, nullptr);
}

void ecs::registry::run_graphics_systems(float delta_time)
{
    run_phase(SystemCategory::Graphics, delta_time, SystemProfiler::Phase::Graphics, &_frame_event_resetters);
    if (_profiler.active())
        _profiler.end_frame();
}

void ecs::registry::run_systems(float delta_time)
{
    run_input_systems(delta_time);
    run_tick(delta_time);
    run_update_systems(delta_time);
    run_graphics_systems(delta_time);
}

void ecs::registry::reset_events(std::vector<std::function<void()>> const& resetters)
{
    for (auto& reset : resetters)
        reset();
}

void ecs::registry::run_shutdown_systems()
{
    SystemContext syscon(*this);
    Command command(*this);

    _runner.run_sequential(ecs::SystemCategory::Shutdown, 0.f, syscon, command);
    command.flush();
}

std::size_t ecs::registry::alive_entity_count() const
{
    return this->_total_entity_count - this->_unused_entities.size();
}

bool ecs::registry::is_entity_valid(ecs::entity const &e) const
{
    if (e >= this->_total_entity_count.load(std::memory_order_acquire))
        return false;
    // Minted after the last delete_entity: never freed.
    if (e >= this->_is_free.size())
        return true;
    // atomic_ref needs a mutable object; this only loads.
    auto &flag = const_cast<std::uint8_t &>(this->_is_free[e]);
    return std::atomic_ref<std::uint8_t>(flag).load(std::memory_order_acquire) == 0;
}

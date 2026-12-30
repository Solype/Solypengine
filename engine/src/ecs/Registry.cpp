#include "ecs/Registry.hpp"
#include "ecs/Entity.hpp"
#include "ecs/SystemContext.hpp"
#include "ecs/SystemManager.hpp"
#include <cstddef>
#include <condition_variable>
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
        return entity(this->_total_entity_count.fetch_add(1), 0);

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

ecs::entity ecs::registry::entity_from_index(std::size_t idx) const
{
    return entity_at(this->_generations, idx);
}

void ecs::registry::delete_entity(entity const &e)
{
    // A stale handle would otherwise delete whatever reuses its index.
    if (!is_entity_valid(e))
        return;
    for (auto &destructor : this->_destructors) {
        destructor.second(*this, e);
    }
    this->_unused_entities.insert(e);
    if (this->_is_free.size() < this->_total_entity_count)
        this->_is_free.resize(this->_total_entity_count, 0);
    if (e < this->_is_free.size())
        std::atomic_ref<std::uint8_t>(this->_is_free[e]).store(1, std::memory_order_release);
    if (this->_generations.size() < this->_total_entity_count)
        this->_generations.resize(this->_total_entity_count, 0);
    ++this->_generations[e];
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

void ecs::registry::share(std::size_t shares, std::function<void(std::size_t)> const &work)
{
    std::call_once(_foreach_started, [this] { _foreach_pool.run(kForeachThreads - 1); });
    std::atomic<std::size_t> next = 0;
    // The others have references to what is here: it can't be left by an exception.
    auto const take = [&]() noexcept {
        for (std::size_t part; (part = next.fetch_add(1, std::memory_order_relaxed)) < shares;)
            work(part);
    };
    std::size_t left = kForeachThreads - 1;
    std::mutex mutex;
    std::condition_variable done;
    // Made here and not in foreach(): a thread keeps its last task, whose code
    // would go with the plugin that called it.
    for (std::size_t i = 1; i < kForeachThreads; ++i)
        _foreach_pool.add_task([&]() noexcept {
            take();
            // Told under the lock: past it, these may be gone.
            std::lock_guard<std::mutex> lock(mutex);
            if (--left == 0)
                done.notify_one();
        });
    take();
    std::unique_lock<std::mutex> lock(mutex);
    done.wait(lock, [&left] { return left == 0; });
}

void ecs::registry::run_startup_systems()
{
    SystemContext syscon(*this);
    Command command(*this);

    _runner.run_sequential(ecs::SystemCategory::Startup, 0.f, syscon, command);
    command.flush();
}

void ecs::registry::run_startup_systems(std::string const& owner)
{
    SystemContext syscon(*this);
    Command command(*this);

    _runner.run_sequential(ecs::SystemCategory::Startup, 0.f, syscon, command, &owner);
    command.flush();
}

void ecs::registry::run_phase(SystemCategory category, float delta_time, SystemProfiler::Phase phase,
                              resetters_t const *resetters)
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
    run_phase(SystemCategory::PreTick, delta_time, SystemProfiler::Phase::PreTick, nullptr);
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

void ecs::registry::reset_events(resetters_t const& resetters)
{
    for (auto& [type, reset] : resetters)
        reset();
}

void ecs::registry::begin_owner(std::string name)
{
    _owner = std::move(name);
    _systems.set_owner(_owner);
}

void ecs::registry::end_owner()
{
    begin_owner("");
}

void ecs::registry::record_owned(std::vector<OwnedType> Owned::*kind, std::type_index type, std::size_t slot)
{
    if (kind == &Owned::resources)
        for (auto& [owner, owned] : _owned)
            std::erase_if(owned.resources, [&](OwnedType const& t) { return t.type == type; });
    if (!_owner.empty())
        (_owned[_owner].*kind).push_back(OwnedType{ type, slot });
}

void ecs::registry::unload_owner(std::string const& owner)
{
    // Systems first: they're what reads everything else.
    auto removed = _systems.remove_systems_of(owner);

    if (auto it = _owned.find(owner); it != _owned.end()) {
        // Out of the map first: remove_component_type edits it.
        Owned const owned = std::move(it->second);
        _owned.erase(it);

        for (auto const& event : owned.events) {
            set_slot(_event_slots, event.slot, nullptr);
            _tick_event_resetters.erase(event.type);
            _frame_event_resetters.erase(event.type);
            _events.erase(event.type);
        }
        for (auto const& resource : owned.resources) {
            set_slot(_resource_slots, resource.slot, nullptr);
            _resources.erase(resource.type);
        }
        // Takes along the other owners' systems using them (a game kept
        // running without a plugin, say).
        for (auto const& component : owned.components) {
            auto const users = remove_component_type(component.type, component.slot);
            removed.insert(removed.end(), users.begin(), users.end());
        }
    }
    systems_removed(removed);
}

bool ecs::registry::unload_system(SystemManager::SystemId const& id)
{
    auto const removed = _systems.remove_system(id);
    systems_removed(removed);
    return !removed.empty();
}

ecs::SystemManager::SystemId ecs::registry::replace_system(SystemManager::SystemId const& old,
    std::unique_ptr<ISystem> sys)
{
    _profiler.forget(old.address());
    return _systems.replace_system(old, std::move(sys));
}

std::vector<ecs::ISystem const*> ecs::registry::remove_component_type(std::type_index type, std::size_t slot)
{
    auto removed = _systems.remove_systems_using(type);

    set_slot(_component_slots, slot, nullptr);
    _destructors.erase(type);
    _components_arrays.erase(type);
    std::erase_if(_component_infos, [&](auto const& info) { return info->type == type; });
    // Nobody's anymore: if it's registered again, it's the new owner's.
    for (auto& [owner, owned] : _owned)
        std::erase_if(owned.components, [&](OwnedType const& t) { return t.type == type; });
    return removed;
}

void ecs::registry::systems_removed(std::vector<ISystem const*> const& removed)
{
    if (removed.empty())
        return;
    for (auto const* sys : removed)
        _profiler.forget(sys);
    _systems.build_dependencies(false);
}

void ecs::registry::delete_all_entities()
{
    for (std::size_t id = 0; id < _total_entity_count; ++id) {
        entity const e = entity_from_index(id);
        if (is_entity_valid(e))
            delete_entity(e);
    }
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

std::size_t ecs::registry::entity_id_limit() const
{
    return this->_total_entity_count;
}

std::vector<ecs::ComponentInfo const *> ecs::registry::component_infos() const
{
    std::vector<ComponentInfo const *> infos;
    infos.reserve(_component_infos.size());
    for (auto const& info : _component_infos)
        infos.push_back(info.get());
    return infos;
}

bool ecs::registry::is_entity_valid(ecs::entity const &e) const
{
    if (e >= this->_total_entity_count.load(std::memory_order_acquire))
        return false;
    // Minted after the last delete_entity: never freed, generation 0.
    if (e >= this->_is_free.size())
        return e.generation() == 0;
    // atomic_ref needs a mutable object; this only loads.
    auto &flag = const_cast<std::uint8_t &>(this->_is_free[e]);
    return std::atomic_ref<std::uint8_t>(flag).load(std::memory_order_acquire) == 0
        && e.generation() == this->_generations[e];
}

#include "ecs/Registry.hpp"
#include "ecs/Entity.hpp"
#include "ecs/SystemContext.hpp"
#include "ecs/SystemManager.hpp"
#include <cstddef>
#include <cstdio>
#include <mutex>

using SysId = ecs::SystemManager::SystemId;

ecs::registry::registry() :
    _runner(_systems)
{}

ecs::entity ecs::registry::create_entity()
{
    if (this->_unused_entities.empty()) {
        auto e = entity(this->_total_entity_count);
        this->_total_entity_count++;
        return e;
    }

    std::size_t entity = *this->_unused_entities.begin();
    this->_unused_entities.erase(this->_unused_entities.begin());
    return this->entity_from_index(entity);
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

void ecs::registry::run_systems(float delta_time)
{
    SystemContext syscon(*this);
    Command command(*this);

    _runner.run_sequential(ecs::SystemCategory::Input, delta_time, syscon, command);
    _runner.run(delta_time, syscon, command);
    _runner.run_sequential(ecs::SystemCategory::Graphics, delta_time, syscon, command);
    reset_events();
    command.flush();
    print_entity_stats();
}

void ecs::registry::print_entity_stats() const
{
    std::size_t recycled = _unused_entities.size();
    std::size_t alive = _total_entity_count - recycled;

    printf("[ECS] entities: alive=%zu recycled=%zu total_allocated=%zu\n",
        alive, recycled, _total_entity_count);
}

void ecs::registry::reset_events()
{
    for (auto& reset : _event_resetters)
        reset();
}

void ecs::registry::run_shutdown_systems()
{
    SystemContext syscon(*this);
    Command command(*this);

    _runner.run_sequential(ecs::SystemCategory::Shutdown, 0.f, syscon, command);
    command.flush();
}

bool ecs::registry::is_entity_valid(ecs::entity const &e) const
{
    if (e >= this->_total_entity_count) {
        return false;
    }
    if (this->_unused_entities.find(e) == this->_unused_entities.end()) {
        return true;
    }
    return false;
}

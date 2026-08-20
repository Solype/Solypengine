#include "ecs/Registry.hpp"
#include "ecs/Entity.hpp"
#include "ecs/SystemContext.hpp"
#include <cstddef>
#include <cstdio>
#include <mutex>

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

int ecs::registry::add_system(std::unique_ptr<ISystem> &&sys)
{
    int len = this->_systems.size();
    this->_systems.push_back(std::move(sys));
    return len;
}

void ecs::registry::remove_system(int id)
{
    if (this->_systems.size() < id) {
        return;
    }
    this->_systems[id].reset();
}

void ecs::registry::run_systems(float delta_time)
{
    SystemContext syscon(*this);
    Command command(*this);

    for (auto &sys : this->_systems) {
        if (sys != nullptr) {
            sys->run(delta_time, syscon, command);
        }
    }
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

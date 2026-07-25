#include "public/ecs/Registry.hpp"
#include "public/ecs/SystemContext.hpp"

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

    for (auto &sys : this->_systems) {
        if (sys != nullptr) {
            sys->run(delta_time, syscon);
        }
    }
}

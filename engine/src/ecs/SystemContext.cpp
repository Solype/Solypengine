#include "ecs/SystemContext.hpp"
#include "ecs/Entity.hpp"

ecs::SystemContext::SystemContext(ecs::registry &reg):
    _registry(reg), _command(reg)
{}

bool ecs::SystemContext::is_valid(ecs::entity e)
{
    return _registry.is_entity_valid(e);
}

ecs::entity ecs::SystemContext::entity_from_index(std::size_t index) const
{
    return _registry.entity_from_index(index);
}

std::size_t ecs::SystemContext::entity_count()
{
    return _registry.alive_entity_count();
}

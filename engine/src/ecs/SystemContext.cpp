#include "ecs/SystemContext.hpp"
#include "ecs/Entity.hpp"

ecs::SystemContext::SystemContext(ecs::registry &reg):
    _registry(reg), _command(reg)
{}

bool ecs::SystemContext::is_valid(ecs::entity e)
{
    return _registry.is_entity_valid(e);
}

ecs::Command &ecs::SystemContext::command()
{
    return _command;
}

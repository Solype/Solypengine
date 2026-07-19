#include "private/ecs/SystemContext.hpp"

int function()
{
    ecs::registry reg;

    ecs::SystemContext con(reg);
    con.query<int>();
    return 0;
}

ecs::SystemContext::SystemContext(ecs::registry &reg):
    _registry(reg)
{}

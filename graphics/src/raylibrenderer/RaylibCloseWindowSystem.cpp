#include "graphics/raylibrenderer/RaylibCloseWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"

namespace renderer {

RaylibCloseWindowSystem::RaylibCloseWindowSystem(RaylibRenderer& renderer)
    : _renderer(renderer)
{
}

void RaylibCloseWindowSystem::run(float, ecs::SystemContext&, ecs::Command&)
{
    _renderer.close_window();
}

std::unordered_set<std::type_index> RaylibCloseWindowSystem::get_write_dependencies()
{
    return {};
}

std::unordered_set<std::type_index> RaylibCloseWindowSystem::get_read_dependencies()
{
    return {};
}

}

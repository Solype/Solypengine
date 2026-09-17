#include "graphics/raylibrenderer/RaylibCloseWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"

namespace renderer {

RaylibCloseWindowSystem::RaylibCloseWindowSystem(RaylibRenderer const& renderer)
    : _renderer(renderer)
{
}

void RaylibCloseWindowSystem::run(float, ecs::SystemContext&, ecs::Command&)
{
    _renderer.close_window();
}

std::unordered_set<std::type_index> RaylibCloseWindowSystem::get_dependencies()
{
    return {};
}

}

#include "graphics/raylibrenderer/RaylibInitWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"

namespace renderer {

RaylibInitWindowSystem::RaylibInitWindowSystem(RaylibRenderer const& renderer, int width, int height, std::string title)
    : _renderer(renderer), _width(width), _height(height), _title(std::move(title))
{
}

void RaylibInitWindowSystem::run(float, ecs::SystemContext&, ecs::Command&)
{
    _renderer.init_window(_width, _height, _title);
}

std::unordered_set<std::type_index> RaylibInitWindowSystem::get_dependencies()
{
    return {};
}

}

#include "graphics/raylibrenderer/RaylibInitWindowSystem.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"

namespace renderer {

RaylibInitWindowSystem::RaylibInitWindowSystem(RaylibRenderer const& renderer)
    : _renderer(renderer)
{
}

void RaylibInitWindowSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto info = sys_con.resource<WindowInfo>();
    if (!info.is_valid())
        return;

    _renderer.init_window(info->width, info->height, info->title);
    _renderer.set_close_on_escape(info->close_on_escape);
}

}

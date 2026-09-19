#include "graphics/raylibrenderer/RaylibLoadAssetsSystem.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "ecs/Command.hpp"

namespace renderer {

RaylibLoadAssetsSystem::RaylibLoadAssetsSystem(RaylibRenderer& renderer)
    : _renderer(renderer)
{
}

void RaylibLoadAssetsSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto store = sys_con.resource<assets::AssetStore>();
    if (!store.is_valid() || store.get()->pending().empty())
        return;

    _renderer.load_assets(*store.get());
    store.get()->clear_pending();
}

}

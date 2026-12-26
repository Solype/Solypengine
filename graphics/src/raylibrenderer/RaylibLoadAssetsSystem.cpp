#include "graphics/raylibrenderer/RaylibLoadAssetsSystem.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "ecs/Command.hpp"
#include <algorithm>
#include <variant>

namespace renderer {

RaylibLoadAssetsSystem::RaylibLoadAssetsSystem(RaylibRenderer& renderer)
    : _renderer(renderer)
{
}

void RaylibLoadAssetsSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto store = sys_con.resource<assets::AssetStore>();
    if (!store.is_valid())
        return;

    auto pending = store->take_pending();
    if (pending.empty())
        return;

    _renderer.load_assets(pending);
    if (auto metrics = sys_con.resource<TextMetrics>(); metrics.is_valid()
        && std::ranges::any_of(pending, [](auto const& asset) { return std::holds_alternative<assets::FontAsset>(asset.second); }))
        ++metrics->version;
}

}

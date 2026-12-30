#pragma once

#include "ecs/BaseSystem.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/TextMetrics.hpp"

namespace renderer {

class RaylibRenderer;

// Runs every frame (Graphics category, registered after the init-window
// system so the window/audio device already exist by the first frame) and
// drains whatever's newly pending in the AssetStore resource into the
// backend's own asset cache — so registering an asset at any point during
// the game, not just from GameInterface::on_init, gets picked up on the
// next Graphics phase (the same frame, if registered from a Game system,
// since Game runs before Graphics). No-op when nothing is pending.
class RaylibLoadAssetsSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<>>,
    ecs::Resources<assets::AssetStore, TextMetrics>
> {
public:
    explicit RaylibLoadAssetsSystem(RaylibRenderer& renderer);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    RaylibRenderer& _renderer;
};

}

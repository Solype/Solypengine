#pragma once

#include "ecs/BaseSystem.hpp"
#include "graphics/AssetStore.hpp"

namespace renderer {

class RaylibRenderer;

// Runs once at Startup, after RaylibInitWindowSystem (registration order
// decides that — see Core::register_native_systems), and pushes whatever
// is in the AssetStore resource into the backend's own asset cache.
class RaylibLoadAssetsSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<assets::AssetStore>
> {
public:
    explicit RaylibLoadAssetsSystem(RaylibRenderer& renderer);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Startup; }

private:
    RaylibRenderer& _renderer;
};

}

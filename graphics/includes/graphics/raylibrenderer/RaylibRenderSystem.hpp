#pragma once
#include "RaylibRenderer.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include "ecs/EngineState.hpp"
#include "components/GlobalTransform.hpp"
#include "components/components2d.hpp"
#include "graphics/components3d.hpp"
#include "graphics/WindowInfo.hpp"

namespace renderer {

class RaylibRenderSystem : public ecs::BaseSystem<
    ecs::Components<
        ecs::GlobalTransform,
        components2d::Rect,
        components2d::Circle,
        components2d::Sprite,
        components2d::SpriteFrame,
        components2d::Text,
        components2d::Visibility,
        components2d::Camera2D,
        components3d::Cuboid,
        components3d::Sphere3D,
        components3d::Camera
    >,
    ecs::Resources<ecs::EngineState, WindowInfo>
> {

public:
    explicit RaylibRenderSystem(RaylibRenderer const& renderer);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    RaylibRenderer const& _renderer;
};
}

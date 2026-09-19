#pragma once
#include "RaylibRenderer.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include "ecs/EngineState.hpp"
#include "game/GlobalTransform.hpp"
#include "graphics/components2d.hpp"

namespace renderer {

class RaylibRenderSystem : public ecs::BaseSystem<
    ecs::Components<
        ecs::GlobalTransform,
        components2d::Rect,
        components2d::Circle,
        components2d::Sprite,
        components2d::Text,
        components2d::Visibility
    >,
    ecs::Resources<ecs::EngineState>
> {

public:
    explicit RaylibRenderSystem(RaylibRenderer const& renderer);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    RaylibRenderer const& _renderer;
};
}

#pragma once
#include "RaylibRenderer.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include "game/GlobalTransform.hpp"
#include "graphics/components2d.hpp"

namespace renderer {

class RaylibRenderSystem : public ecs::BaseSystem<
    ecs::Components<
        ecs::GlobalTransform,
        components2d::Rect,
        components2d::Circle,
        components2d::Sprite,
        components2d::Text
    >
> {

public:
    RaylibRenderSystem(RaylibRenderer const& renderer, bool& should_stop);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Graphics; }

private:
    RaylibRenderer const& _renderer;
    bool& _should_stop;
};
}

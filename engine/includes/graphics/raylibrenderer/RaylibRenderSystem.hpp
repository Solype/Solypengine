#pragma once
#include "RaylibRenderer.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/SystemAccessor.hpp"
#include "game/GlobalTransform.hpp"
#include "graphics/components2d.hpp"

namespace renderer {

class RaylibRenderSystem : public ecs::BaseSystem<components2d::Rect, ecs::GlobalTransform, components2d::Circle, components2d::Sprite, components2d::Text> {
public:
    explicit RaylibRenderSystem(RaylibRenderer const& renderer);

    void execute(float dt, ecs::SystemAccessor<components2d::Rect, ecs::GlobalTransform, components2d::Circle, components2d::Sprite, components2d::Text> sys_con) override;

private:
    RaylibRenderer const& _renderer;
};
}

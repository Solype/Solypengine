#pragma once

#include "ecs/BaseSystem.hpp"
#include "graphics/TextMetrics.hpp"
#include "graphics/WindowInfo.hpp"

namespace renderer {

class RaylibRenderer;

class RaylibInitWindowSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<WindowInfo, TextMetrics>> {
public:
    explicit RaylibInitWindowSystem(RaylibRenderer const& renderer);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Startup; }

private:
    RaylibRenderer const& _renderer;
};

}

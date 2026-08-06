#pragma once
#include "RaylibRenderer.hpp"

namespace renderer {

class RaylibRenderSystem : public ecs::ISystem {
public:
    explicit RaylibRenderSystem(RaylibRenderer const& renderer);

    void run(float dt, ecs::SystemContext& sys_con) override;

private:
    RaylibRenderer const& _renderer;
};
}

#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"

// Spins one entity continuously — purely decorative, demonstrates that
// rendering now reads rotation from GlobalTransform (see
// RaylibRenderSystem::execute).
class SpinnerSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>
> {
public:
    explicit SpinnerSystem(ecs::entity spinner);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _spinner;
};

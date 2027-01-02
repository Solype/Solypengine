#pragma once

#include "ecs/BaseSystem.hpp"
#include "graphics/components3d.hpp"

// Makes the age of every components3d::Particles go on, and removes those that
// are over and say so. The rest comes from it when they are drawn:
// graphics/ParticleMotion.hpp.
class ParticleSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<components3d::Particles>>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

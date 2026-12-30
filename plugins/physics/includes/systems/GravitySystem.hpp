#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/Airborne.hpp"
#include "components/Transform.hpp"
#include "physics/LandedEvent.hpp"

// Integrates every Airborne entity's altitude (Transform z) under its own
// gravity until it reaches the ground plane, then snaps it to z = 0,
// removes Airborne and publishes a physics::LandedEvent. Planar movement
// (MovementSystem, x/y) keeps running independently while airborne —
// both write Transform, so the scheduler already serializes them.
class GravitySystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<ecs::Transform, physics::Airborne>>,
    ecs::Resources<>,
    ecs::Events<physics::LandedEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

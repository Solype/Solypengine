#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Event.hpp"
#include "physics/CollisionEvent.hpp"

// Prints every collision it sees — a minimal end-to-end test of
// Collider2D -> CollisionSystem -> ecs::Event<CollisionEvent>.
class DemoCollisionSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

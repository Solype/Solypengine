#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Event.hpp"
#include "game/GlobalTransform.hpp"
#include "physics/Collider2D.hpp"
#include "physics/CollisionEvent.hpp"

// Naive O(n^2) AABB overlap check over every Collider2D entity, each
// frame. Fine for the entity counts this engine deals with today; revisit
// with broad-phase partitioning if that stops being true.
class CollisionSystem : public ecs::BaseSystem<
    ecs::Components<ecs::GlobalTransform, physics::Collider2D>,
    ecs::Resources<>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

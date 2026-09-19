#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Event.hpp"
#include "game/GlobalTransform.hpp"
#include "physics/Collider2D.hpp"
#include "physics/CollisionEvent.hpp"

// Naive O(n^2) oriented-box (OBB) overlap check over every Collider2D
// entity, each frame — Collider2D itself stays an axis-aligned half-extent
// box, but the entity's own GlobalTransform rotation (z) is applied before
// testing, via the separating-axis theorem, so a rotated entity's actual
// (rotated) bounds are what get tested, not its unrotated AABB. Fine for
// the entity counts this engine deals with today; revisit with
// broad-phase partitioning if that stops being true.
class CollisionSystem : public ecs::BaseSystem<
    ecs::Components<ecs::GlobalTransform, physics::Collider2D>,
    ecs::Resources<>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

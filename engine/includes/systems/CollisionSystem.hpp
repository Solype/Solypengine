#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "components/Collider2D.hpp"
#include "components/Velocity.hpp"
#include "components/RigidBody.hpp"
#include "physics/CollisionEvent.hpp"

// Naive O(n^2) oriented-box (OBB) overlap check over every Collider2D
// entity, each frame — Collider2D itself stays an axis-aligned half-extent
// box, but the entity's own GlobalTransform rotation (z) is applied before
// testing, via the separating-axis theorem, so a rotated entity's actual
// (rotated) bounds are what get tested, not its unrotated AABB. Fine for
// the entity counts this engine deals with today; revisit with
// broad-phase partitioning if that stops being true.
//
// Entities carrying Velocity get their test box "swept" (recentered on
// this frame's travel and inflated along it) before the SAT check, so a
// fast enough mover can't fully cross another collider between two frames
// without a CollisionEvent ever firing. This is an approximation of
// continuous collision detection (not exact time-of-impact), but it's
// symmetric and only changes behavior for entities that actually move.
//
// CollisionEvent is published for every overlapping pair regardless.
// Physical response (push-apart + velocity cancel/reflect) only happens
// for pairs where BOTH sides carry a RigidBody — everything else stays
// detection-only, same as before.
class CollisionSystem : public ecs::BaseSystem<
    ecs::Components<ecs::GlobalTransform, ecs::Transform, physics::Collider2D, physics::Velocity, physics::RigidBody>,
    ecs::Resources<>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

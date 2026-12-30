#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "components/Collider2D.hpp"
#include "components/Velocity.hpp"
#include "components/RigidBody.hpp"
#include "physics/CollisionEvent.hpp"
#include "physics/CollisionStats.hpp"
#include "spatialgrid/SpatialGrid.hpp"

// Oriented-box (OBB) overlap check over every Collider2D entity, each
// frame — Collider2D itself stays an axis-aligned half-extent box, but the
// entity's own GlobalTransform rotation (z) is applied before testing, via
// the separating-axis theorem, so a rotated entity's actual (rotated)
// bounds are what get tested, not its unrotated AABB.
//
// Both the per-entity test-data pass and the pair test/resolution pass
// are plain sequential loops, not dispatched across threads — tried,
// measured, and reverted: at this engine's actual scale (a few hundred
// entities, a few hundred candidate pairs at most) per-task dispatch
// overhead (lock + queue + condition_variable wake) ran 5x to 250x slower
// than just doing the arithmetic inline. Parallelizing only pays for
// itself once the work per item is heavy enough to dwarf that fixed cost,
// which nothing in here is.
//
// The broad phase is a physics::SpatialGrid (see
// spatialgrid/SpatialGrid.hpp): a shared resource this system only reads.
// MovementSystem is the one that rebuilds it every frame (reset() then
// insert() for every collider, moving or not) — it runs earlier in the
// frame and already computes everyone's fresh position, so it keeps the
// index in sync as a side effect instead of this system recomputing an
// equivalent one of its own. Candidate pairs are only the ones whose
// AABBs could plausibly overlap, instead of every pair in the scene.
//
// Two Collider2D only reach the narrow-phase SAT test at all if they
// share a channel bit (see Collider2D::channels) — same idea as Unity's
// collision layers, letting entities exist in the same space without
// interacting (e.g. two channels of bullets that shouldn't hit each
// other).
//
// Entities carrying Velocity get their test box "swept" (recentered on
// this frame's travel and inflated along it) before the SAT check, so a
// fast enough mover can't fully cross another collider between two frames
// without a CollisionEvent ever firing. This is an approximation of
// continuous collision detection (not exact time-of-impact), but it's
// symmetric and only changes behavior for entities that actually move.
//
// CollisionEvent is published for every overlapping (same-channel) pair
// regardless. Physical response (push-apart + velocity cancel/reflect)
// only happens for pairs where BOTH sides carry a RigidBody — everything
// else stays detection-only, same as before.
class CollisionSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<ecs::GlobalTransform, physics::Collider2D, physics::RigidBody>, ecs::RWComp<ecs::Transform, physics::Velocity>>,
    ecs::Resources<physics::SpatialGrid, physics::CollisionStats>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    // Last frame's counts, so this frame's `entries`/`new_events` can
    // reserve() up front instead of paying repeated grow-and-copy
    // reallocations as they fill back up from empty — both barely change
    // frame to frame, so last frame's is a cheap, good-enough estimate.
    std::size_t _last_entry_count = 0;
    std::size_t _last_event_count = 0;
};

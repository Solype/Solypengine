#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/Collider2D.hpp"
#include "components/Transform.hpp"
#include "components/Velocity.hpp"
#include "spatialgrid/SpatialGrid.hpp"

// Integrates position from velocity for every entity carrying both a
// Transform and a Velocity: pos += velocity * dt, once, every frame. The
// engine's one place that turns "this entity moves at this rate" into an
// actual position change — game code sets Velocity and never hand-rolls
// its own pos += v * dt.
//
// A plain sequential loop, not dispatched across threads — tried,
// measured, and reverted: at this engine's actual scale (a few hundred
// entities at most) per-task dispatch overhead (lock + queue + condition_
// variable wake) ran 5x to 50x slower than just integrating inline.
// Parallelizing only pays for itself once the work per entity is heavy
// enough to dwarf that fixed cost, and "a couple of float ops" never is —
// this engine has no per-entity dispatch primitive left for exactly that
// reason (see Command.hpp's git history if reviving one is ever worth it).
//
// Also the one place that rebuilds the shared physics::SpatialGrid
// broad-phase index every frame (reset() then insert() for every
// Collider2D, moving or not) — this system already computes each mover's
// fresh position, and Transform (not GlobalTransform, which
// TransformSystem hasn't recomputed yet at this point in the frame) is
// exactly what the grid needs, so building it here means CollisionSystem
// (which runs later, after TransformSystem) can just read it instead of
// rebuilding its own.
class MovementSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<physics::Velocity, physics::Collider2D>, ecs::RWComp<ecs::Transform>>,
    ecs::Resources<physics::SpatialGrid>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    // How many Collider2D entities the last frame's grid-build pass
    // found, so this frame can reserve() its `boxes` vector up front
    // instead of paying repeated grow-and-copy reallocations as it fills
    // back up from empty — the count barely changes frame to frame, so
    // last frame's is a cheap, good-enough estimate for this one's.
    std::size_t _last_box_count = 0;
};

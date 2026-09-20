#pragma once

namespace physics {

// Opt-in: CollisionSystem only pushes bodies apart and adjusts their
// Velocity for pairs where BOTH entities carry one. Without it, Collider2D
// still detects and reports CollisionEvent exactly as before — nothing
// physically reacts on its own.
struct RigidBody {
    // Never moved by collision response, but still absorbs the resolution
    // when paired against a dynamic body (which then takes the whole
    // correction instead of splitting it).
    bool is_static = false;

    // 0 = fully inelastic (the velocity component pointing into the other
    // body is just cancelled); 1 = fully elastic (that component bounces
    // back at the same speed).
    float restitution = 0.0f;
};

}

#pragma once

namespace physics {

// Height above the ground plane is the entity's own Transform z (every
// planar system — movement, collision — only ever reads x/y, so z is free
// to mean "altitude"). While an entity carries Airborne, GravitySystem
// pulls that z down under `gravity` until it reaches the ground (z = 0),
// then removes this component and publishes a physics::LandedEvent.
//
// Set vertical_speed > 0 for a jump/launch, leave it at 0 to just drop
// from wherever z currently is.
struct Airborne {
    float vertical_speed = 0.0f;
    float gravity = 980.0f;
};

}

#pragma once

#include <glm/glm.hpp>

namespace physics {

// Makes a physics::Collider3D entity move: PhysicsSystem3D integrates
// gravity and velocity into its Transform, and resolves its contacts
// (pushes, friction, bounce, tumbling). Gameplay space: z is up.
//
// Game code drives it by writing linear_velocity (e.g. a character sets
// x/y from input every frame and leaves z to gravity) or calling
// apply_impulse(); PhysicsSystem3D is the one place that moves it — don't
// also give it a physics::Velocity, MovementSystem would move it twice.
// Teleporting through Transform works: the physics reads it back every
// frame.
struct RigidBody3D {
    enum class Type {
        // Moved by gravity, velocity and contacts.
        Dynamic,
        // Moved only by its own velocity, pushes dynamic bodies but is never
        // pushed back (moving platforms, doors).
        Kinematic,
        // Never moves — same as a Collider3D without any RigidBody3D.
        Static,
    };

    Type type = Type::Dynamic;
    float mass = 1.0f;

    // World units per second / radians per second (world axes).
    glm::vec3 linear_velocity{0.0f};
    glm::vec3 angular_velocity{0.0f};

    // Fraction of velocity lost per second (roughly), air drag.
    float linear_damping = 0.05f;
    float angular_damping = 0.1f;
    float gravity_scale = 1.0f;

    // Contacts never rotate it — characters that must stay upright. Its
    // rotation is then entirely the game's (through Transform).
    bool lock_rotation = false;

    // Bodies at rest for a moment stop being simulated until something
    // moves into them or their velocity is set — piles of crates cost
    // nothing while nobody touches them.
    bool can_sleep = true;

    // Written by the physics, read by the game.
    // Standing on something (a contact whose normal points against
    // gravity) during the last step. physics::LandedEvent fires the frame
    // this turns true.
    bool grounded = false;
    bool asleep = false;
    float sleep_timer = 0.0f;

    void apply_impulse(glm::vec3 impulse)
    {
        if (type != Type::Dynamic || mass <= 0.0f)
            return;
        linear_velocity += impulse / mass;
        wake_up();
    }

    void wake_up()
    {
        asleep = false;
        sleep_timer = 0.0f;
    }
};

}

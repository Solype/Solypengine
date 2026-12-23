#include "physics/Descriptions.hpp"
#include "components/Airborne.hpp"
#include "components/Collider2D.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Velocity.hpp"

void physics::describe_components(ecs::registry& reg)
{
    using namespace physics;

    reg.describe_component<Collider2D>()
        .field("half_extents", &Collider2D::half_extents)
        .field("channels", &Collider2D::channels).mask();

    reg.describe_component<Velocity>()
        .property("velocity", [](Velocity const& v) { return v.vector(); },
            [](Velocity& v, glm::vec2 value) { v.set(value, glm::length(value)); }).step(1.0f)
        .property("max_speed", [](Velocity const& v) { return v.max_speed(); },
            [](Velocity& v, float value) { v.set_max_speed(value); }).range(0.0f, 1.0e6f).step(1.0f);

    reg.describe_component<RigidBody>()
        .field("is_static", &RigidBody::is_static)
        .field("restitution", &RigidBody::restitution).range(0.0f, 1.0f).step(0.01f);

    reg.describe_component<Airborne>()
        .field("vertical_speed", &Airborne::vertical_speed)
        .field("gravity", &Airborne::gravity).step(1.0f);

    reg.describe_component<Collider3D>()
        .enumeration("shape", &Collider3D::shape, { "Box", "Sphere", "Plane", "Capsule", "Mesh" })
        .field("half_extents", &Collider3D::half_extents)
        .field("radius", &Collider3D::radius).range(0.001f, 1.0e6f)
        .field("half_height", &Collider3D::half_height).range(0.001f, 1.0e6f)
        .field("offset", &Collider3D::offset)
        .field("friction", &Collider3D::friction).range(0.0f, 10.0f).step(0.01f)
        .field("restitution", &Collider3D::restitution).range(0.0f, 1.0f).step(0.01f)
        .field("channels", &Collider3D::channels).mask()
        .field("is_trigger", &Collider3D::is_trigger);

    reg.describe_component<RigidBody3D>()
        .enumeration("type", &RigidBody3D::type, { "Dynamic", "Kinematic", "Static" })
        .field("mass", &RigidBody3D::mass).range(0.001f, 1.0e6f)
        .field("linear_velocity", &RigidBody3D::linear_velocity)
        .field("angular_velocity", &RigidBody3D::angular_velocity).step(0.01f)
        .field("linear_damping", &RigidBody3D::linear_damping).range(0.0f, 100.0f).step(0.01f)
        .field("angular_damping", &RigidBody3D::angular_damping).range(0.0f, 100.0f).step(0.01f)
        .field("gravity_scale", &RigidBody3D::gravity_scale).step(0.01f)
        .field("lock_rotation", &RigidBody3D::lock_rotation)
        .field("can_sleep", &RigidBody3D::can_sleep)
        .read_only("grounded", &RigidBody3D::grounded)
        // Scenery can start settled.
        .property("asleep", [](RigidBody3D const& b) { return b.asleep; },
            [](RigidBody3D& b, bool asleep) {
                // Woken for good: not about to doze off again.
                if (asleep)
                    b.asleep = true;
                else
                    b.wake_up();
            });
}

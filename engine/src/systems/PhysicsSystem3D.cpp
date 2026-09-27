#include "systems/PhysicsSystem3D.hpp"
#include "ecs/Command.hpp"
#include <utility>
#include <vector>

namespace {

physics::Body3D::Shape to_body_shape(physics::Collider3D::Shape shape)
{
    switch (shape) {
        case physics::Collider3D::Shape::Sphere: return physics::Body3D::Shape::Sphere;
        case physics::Collider3D::Shape::Plane: return physics::Body3D::Shape::Plane;
        case physics::Collider3D::Shape::Box: break;
    }
    return physics::Body3D::Shape::Box;
}

physics::Body3D::Type to_body_type(physics::RigidBody3D::Type type)
{
    switch (type) {
        case physics::RigidBody3D::Type::Kinematic: return physics::Body3D::Type::Kinematic;
        case physics::RigidBody3D::Type::Static: return physics::Body3D::Type::Static;
        case physics::RigidBody3D::Type::Dynamic: break;
    }
    return physics::Body3D::Type::Dynamic;
}

}

void PhysicsSystem3D::execute(float dt, Accessor sys_con, ecs::Command&)
{
    if (dt <= 0.0f)
        return;
    auto world_resource = sys_con.resource<physics::PhysicsWorld3D>();
    if (!world_resource.is_valid())
        return;
    auto locked = world_resource.operator->();
    physics::PhysicsWorld3D &world = *locked.operator->();

    world.bodies.clear();
    for (auto [entity, transform, collider] : sys_con.query<ecs::Transform, physics::Collider3D>()) {
        physics::Body3D body;
        body.id = static_cast<std::uint64_t>(static_cast<std::size_t>(entity));
        body.shape = to_body_shape(collider.shape);
        body.half_extents = collider.half_extents;
        body.radius = collider.radius;
        body.friction = collider.friction;
        body.restitution = collider.restitution;
        body.channels = collider.channels;
        body.is_trigger = collider.is_trigger;
        body.rotation = transform.get_local_rotation();
        body.position = transform.get_local_position() + body.rotation * collider.offset;
        body.type = physics::Body3D::Type::Static;

        if (auto &rigid_body = sys_con.get<physics::RigidBody3D>(entity)) {
            body.type = to_body_type(rigid_body->type);
            body.mass = rigid_body->mass;
            body.linear_velocity = rigid_body->linear_velocity;
            body.angular_velocity = rigid_body->angular_velocity;
            body.linear_damping = rigid_body->linear_damping;
            body.angular_damping = rigid_body->angular_damping;
            body.gravity_scale = rigid_body->gravity_scale;
            body.lock_rotation = rigid_body->lock_rotation;
            body.can_sleep = rigid_body->can_sleep;
            body.asleep = rigid_body->asleep;
            body.sleep_timer = rigid_body->sleep_timer;
            body.grounded = rigid_body->grounded;
        }
        world.bodies.push_back(body);
    }

    world.step(dt);

    for (auto const& body : world.bodies) {
        if (body.type == physics::Body3D::Type::Static)
            continue;
        ecs::entity const entity{ static_cast<std::size_t>(body.id) };
        auto &rigid_body = sys_con.get<physics::RigidBody3D>(entity);
        auto &transform = sys_con.get<ecs::Transform>(entity);
        auto &collider = sys_con.get<physics::Collider3D>(entity);
        if (!rigid_body || !transform || !collider)
            continue;

        rigid_body->linear_velocity = body.linear_velocity;
        rigid_body->angular_velocity = body.angular_velocity;
        rigid_body->asleep = body.asleep;
        rigid_body->sleep_timer = body.sleep_timer;
        rigid_body->grounded = body.grounded;

        // Only when something actually changed: writing marks the
        // Transform dirty, and a sleeping pile should cost TransformSystem
        // nothing.
        Quat const rotation = body.lock_rotation ? transform->get_local_rotation() : body.rotation;
        Vec3 const position = body.position - rotation * collider->offset;
        if (position != transform->get_local_position())
            transform->set_local_position(position);
        if (rotation != transform->get_local_rotation())
            transform->set_local_rotation(rotation);
    }

    if (auto contacts = sys_con.event<physics::Contact3DEvent>(); contacts.is_valid()) {
        std::vector<physics::Contact3DEvent> events;
        events.reserve(world.contacts().size());
        for (auto const& contact : world.contacts())
            events.push_back({
                ecs::entity{ static_cast<std::size_t>(contact.id_a) },
                ecs::entity{ static_cast<std::size_t>(contact.id_b) },
                contact.normal,
                contact.point,
                contact.impulse,
                contact.trigger,
            });
        contacts->replace(std::move(events));
    }

    if (auto landed = sys_con.event<physics::LandedEvent>(); landed.is_valid() && !world.landed().empty()) {
        std::vector<physics::LandedEvent> events;
        for (auto id : world.landed())
            events.push_back({ ecs::entity{ static_cast<std::size_t>(id) } });
        landed->append(std::move(events));
    }
}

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

    // Refresh each Collider3D entity's body in place, creating it the
    // first time. A link left empty afterwards marks a body whose entity
    // (or its Collider3D) is gone.
    _links.assign(world.bodies.size(), Link{});
    sparse_array<physics::RigidBody3D> &rigid_bodies = sys_con.components<physics::RigidBody3D>();
    for (auto [entity, transform, collider] : sys_con.query<ecs::Transform, physics::Collider3D>()) {
        std::size_t const id = static_cast<std::size_t>(entity);
        if (id >= _body_of.size())
            _body_of.resize(id + 1, kNoBody);
        std::uint32_t index = _body_of[id];
        if (index >= world.bodies.size() || world.bodies[index].id != id) {
            index = static_cast<std::uint32_t>(world.bodies.size());
            _body_of[id] = index;
            world.bodies.emplace_back().id = id;
            _links.emplace_back();
        }

        physics::Body3D &body = world.bodies[index];
        body.shape = to_body_shape(collider.shape);
        body.half_extents = collider.half_extents;
        body.radius = collider.radius;
        body.friction = collider.friction;
        body.restitution = collider.restitution;
        body.channels = collider.channels;
        body.is_trigger = collider.is_trigger;
        body.rotation = transform.get_local_rotation();
        body.position = transform.get_local_position() + body.rotation * collider.offset;

        physics::RigidBody3D *rigid_body = rigid_bodies.contains(id) ? &*rigid_bodies[id] : nullptr;
        _links[index] = { &transform, &collider, rigid_body };
        if (!rigid_body) {
            // Static. Also resets what a RigidBody3D removed since last
            // frame left behind.
            physics::Body3D const defaults;
            body.type = physics::Body3D::Type::Static;
            body.mass = defaults.mass;
            body.linear_velocity = defaults.linear_velocity;
            body.angular_velocity = defaults.angular_velocity;
            body.lock_rotation = defaults.lock_rotation;
            body.asleep = false;
            body.sleep_timer = 0.0f;
            body.grounded = false;
            continue;
        }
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

    // Drop the bodies nobody claimed. Back to front: remove_body moves the
    // last body into the hole, and that one has already been checked.
    for (std::size_t i = world.bodies.size(); i-- > 0;) {
        if (_links[i].transform)
            continue;
        std::size_t const id = static_cast<std::size_t>(world.bodies[i].id);
        if (id < _body_of.size() && _body_of[id] == i)
            _body_of[id] = kNoBody;
        world.remove_body(i);
        _links[i] = _links.back();
        _links.pop_back();
        if (i < world.bodies.size())
            _body_of[static_cast<std::size_t>(world.bodies[i].id)] = static_cast<std::uint32_t>(i);
    }

    world.step(dt);

    for (std::size_t i = 0; i < world.bodies.size(); ++i) {
        physics::Body3D const& body = world.bodies[i];
        Link const& link = _links[i];
        if (body.type == physics::Body3D::Type::Static || !link.rigid_body)
            continue;
        physics::RigidBody3D &rigid_body = *link.rigid_body;
        ecs::Transform &transform = *link.transform;

        rigid_body.linear_velocity = body.linear_velocity;
        rigid_body.angular_velocity = body.angular_velocity;
        rigid_body.asleep = body.asleep;
        rigid_body.sleep_timer = body.sleep_timer;
        rigid_body.grounded = body.grounded;

        // Only when something actually changed: writing marks the
        // Transform dirty, and a sleeping pile should cost TransformSystem
        // nothing.
        Quat const rotation = body.lock_rotation ? transform.get_local_rotation() : body.rotation;
        Vec3 const position = body.position - rotation * link.collider->offset;
        if (position != transform.get_local_position())
            transform.set_local_position(position);
        if (rotation != transform.get_local_rotation())
            transform.set_local_rotation(rotation);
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

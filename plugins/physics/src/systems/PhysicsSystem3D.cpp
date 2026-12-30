#include "systems/PhysicsSystem3D.hpp"
#include "ecs/Command.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace {

physics::Body3D::Shape to_body_shape(physics::Collider3D::Shape shape)
{
    switch (shape) {
        case physics::Collider3D::Shape::Sphere: return physics::Body3D::Shape::Sphere;
        case physics::Collider3D::Shape::Plane: return physics::Body3D::Shape::Plane;
        case physics::Collider3D::Shape::Capsule: return physics::Body3D::Shape::Capsule;
        case physics::Collider3D::Shape::Mesh: return physics::Body3D::Shape::Mesh;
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

// How a matrix turns, its scale aside.
Quat rotation_of(glm::mat4 const& matrix)
{
    glm::mat3 axes(matrix);
    for (int i = 0; i < 3; ++i) {
        float const length = glm::length(axes[i]);
        if (length < 1.0e-6f)
            return Quat{ 1.0f, 0.0f, 0.0f, 0.0f };
        axes[i] /= length;
    }
    if (glm::determinant(axes) < 0.0f)
        axes[0] = -axes[0];
    return glm::normalize(glm::quat_cast(axes));
}

}

std::optional<PhysicsSystem3D::Attachment> PhysicsSystem3D::attachment_of(ecs::entity entity, Accessor &sys_con)
{
    auto &transforms = sys_con.components<ecs::Transform>();
    auto &globals = sys_con.components<ecs::GlobalTransform>();
    auto &rigid_bodies = sys_con.components<physics::RigidBody3D>();
    auto &colliders = sys_con.components<physics::Collider3D>();
    auto &attached = sys_con.components<components3d::AttachToBone>();

    // From the Transforms: this tick's GlobalTransforms aren't computed yet.
    Attachment attachment;
    // As many as there can be: no further, parents may loop.
    while (attachment.depth <= static_cast<int>(globals.size())) {
        if (!globals.contains(entity) || !globals[entity]->_parent)
            break;
        glm::mat4 const socket = attached.contains(entity) ? attached[entity]->socket : glm::mat4(1.0f);
        entity = *globals[entity]->_parent;
        if (!sys_con.is_entity_valid(entity) || !transforms.contains(entity))
            break;
        attachment.parent = socket * attachment.parent;
        attachment.parent = transforms[entity]->get_local_matrix() * attachment.parent;
        ++attachment.depth;
        if (!attachment.carrier && rigid_bodies.contains(entity) && colliders.contains(entity)
            && rigid_bodies[entity]->type == physics::RigidBody3D::Type::Dynamic)
            attachment.carrier = entity;
    }
    return attachment.depth > 0 ? std::optional(attachment) : std::nullopt;
}

void PhysicsSystem3D::write_back(physics::Body3D const& body, Link const& link, Accessor &sys_con)
{
    physics::RigidBody3D &rigid_body = *link.rigid_body;
    ecs::Transform &transform = *link.transform;

    rigid_body.linear_velocity = body.linear_velocity;
    rigid_body.angular_velocity = body.angular_velocity;
    rigid_body.asleep = body.asleep;
    rigid_body.sleep_timer = body.sleep_timer;
    rigid_body.grounded = body.grounded;

    Quat rotation;
    Vec3 position;
    if (link.attachment == kNoBody) {
        rotation = body.lock_rotation ? transform.get_local_rotation() : body.rotation;
        position = body.position - rotation * link.collider->offset;
    } else {
        Attachment const& start = _attachments[link.attachment];
        glm::mat4 parent = start.parent;
        // Its own way: what its parent did this tick is taken back out.
        if (body.is_dynamic())
            if (auto const now = attachment_of(sys_con.entity_from_index(body.id), sys_con))
                parent = now->parent;
        // Nothing moved: not through matrices and back for nothing.
        if (body.position == start.position && body.rotation == start.rotation && parent == start.parent)
            return;
        Quat const turned = body.lock_rotation ? start.rotation : body.rotation;
        rotation = glm::normalize(glm::inverse(rotation_of(parent)) * turned);
        position = Vec3(glm::inverse(parent) * glm::vec4(body.position - turned * link.collider->offset, 1.0f));
        // Under a parent flattened to nothing.
        if (!std::isfinite(glm::dot(position, position)))
            return;
    }

    // Only when something actually changed: writing marks the Transform
    // dirty, and a sleeping pile should cost TransformSystem nothing.
    if (position != transform.get_local_position())
        transform.set_local_position(position);
    if (rotation != transform.get_local_rotation())
        transform.set_local_rotation(rotation);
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
    _attachments.clear();
    sparse_array<physics::RigidBody3D> &rigid_bodies = sys_con.components<physics::RigidBody3D>();
    sparse_array<ecs::GlobalTransform> const &globals = sys_con.components<ecs::GlobalTransform>();
    sparse_array<components3d::AttachToBone> const &on_bones = sys_con.components<components3d::AttachToBone>();
    physics::Body3D const defaults;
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
        body.half_height = collider.half_height;
        if (body.mesh != collider.mesh)
            body.mesh = collider.mesh;
        body.friction = collider.friction;
        body.restitution = collider.restitution;
        body.channels = collider.channels;
        body.is_trigger = collider.is_trigger;
        body.rotation = transform.get_local_rotation();
        body.position = transform.get_local_position();
        body.fixed_to = physics::Body3D::kNobody;
        body.restless = !rigid_bodies.contains(id) && on_bones.contains(id);
        std::uint32_t attachment_index = kNoBody;
        // Most have no parent.
        std::optional<Attachment> attachment;
        if (globals.contains(id) && globals[id]->_parent)
            attachment = attachment_of(entity, sys_con);
        if (attachment) {
            body.rotation = glm::normalize(rotation_of(attachment->parent) * body.rotation);
            body.position = Vec3(attachment->parent * glm::vec4(body.position, 1.0f));
        }
        if (collider.offset != Vec3(0.0f))
            body.position += body.rotation * collider.offset;
        if (attachment) {
            attachment->position = body.position;
            attachment->rotation = body.rotation;
            attachment_index = static_cast<std::uint32_t>(_attachments.size());
            _attachments.push_back(*attachment);
        }

        physics::RigidBody3D *rigid_body = rigid_bodies.contains(id) ? &*rigid_bodies[id] : nullptr;
        _links[index] = { &transform, &collider, rigid_body, attachment_index };
        if (!rigid_body) {
            // Static. Also resets what a RigidBody3D removed since last
            // frame left behind.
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

    // What is fixed to a dynamic body moves with it during the step, and
    // pushes the others accordingly.
    for (std::size_t i = 0; i < world.bodies.size(); ++i) {
        if (_links[i].attachment == kNoBody)
            continue;
        physics::Body3D &body = world.bodies[i];
        if (body.is_dynamic())
            continue;
        auto const& carrier = _attachments[_links[i].attachment].carrier;
        if (!carrier)
            continue;
        physics::Body3D const& carrying = world.bodies[_body_of[static_cast<std::size_t>(*carrier)]];
        body.fixed_to = carrying.id;
        if (_links[i].rigid_body || carrying.asleep)
            continue;
        body.type = physics::Body3D::Type::Kinematic;
        body.linear_velocity = carrying.linear_velocity
            + glm::cross(carrying.angular_velocity, body.position - carrying.position);
        body.angular_velocity = carrying.angular_velocity;
    }

    world.step(dt);

    _attached.clear();
    for (std::size_t i = 0; i < world.bodies.size(); ++i) {
        if (!_links[i].rigid_body || world.bodies[i].type == physics::Body3D::Type::Static)
            continue;
        if (_links[i].attachment == kNoBody)
            write_back(world.bodies[i], _links[i], sys_con);
        else
            _attached.push_back(static_cast<std::uint32_t>(i));
    }
    // Then those relative to a parent, once it is where it ends up.
    std::sort(_attached.begin(), _attached.end(), [&](std::uint32_t a, std::uint32_t b) {
        return _attachments[_links[a].attachment].depth < _attachments[_links[b].attachment].depth;
    });
    for (std::uint32_t const i : _attached)
        write_back(world.bodies[i], _links[i], sys_con);

    if (auto contacts = sys_con.event<physics::Contact3DEvent>(); contacts.is_valid()) {
        std::vector<physics::Contact3DEvent> events;
        events.reserve(world.contacts().size());
        for (auto const& contact : world.contacts())
            events.push_back({
                sys_con.entity_from_index(contact.id_a),
                sys_con.entity_from_index(contact.id_b),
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
            events.push_back({ sys_con.entity_from_index(id) });
        landed->append(std::move(events));
    }
}

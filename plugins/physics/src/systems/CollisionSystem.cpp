#include "systems/CollisionSystem.hpp"
#include "ecs/Command.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

struct Entry {
    ecs::entity entity;
    glm::vec2 position;             // actual current world position
    glm::vec2 sweep_position;       // box center used for the SAT test (may be pulled back to the swept midpoint)
    glm::vec2 sweep_half_extents;   // half-extents used for the SAT test (may be inflated by this frame's travel)
    glm::vec2 axis_x;               // the box's own local axes, already rotated into
    glm::vec2 axis_y;               // world space (unit vectors)
    std::uint32_t channels;
    physics::Velocity* velocity;
    physics::RigidBody const* rigid_body;
    ecs::Transform* transform;
};

// Separating-axis theorem for two oriented boxes, tracking the axis of
// least overlap instead of bailing out on the first separating one — that
// axis and its overlap depth double as the minimum translation vector
// needed to push the two boxes apart. Returns nullopt if any axis
// separates them (no overlap). The normal points from a toward b.
std::optional<std::pair<glm::vec2, float>> obb_mtv(Entry const& a, Entry const& b)
{
    glm::vec2 const d = b.sweep_position - a.sweep_position;
    std::array<glm::vec2, 4> const axes{ a.axis_x, a.axis_y, b.axis_x, b.axis_y };

    glm::vec2 best_axis{0.0f, 0.0f};
    float best_overlap = std::numeric_limits<float>::max();

    for (glm::vec2 const& axis : axes) {
        float const radius_a = a.sweep_half_extents.x * std::abs(glm::dot(a.axis_x, axis))
            + a.sweep_half_extents.y * std::abs(glm::dot(a.axis_y, axis));
        float const radius_b = b.sweep_half_extents.x * std::abs(glm::dot(b.axis_x, axis))
            + b.sweep_half_extents.y * std::abs(glm::dot(b.axis_y, axis));

        float const distance = glm::dot(d, axis);
        float const overlap = radius_a + radius_b - std::abs(distance);
        if (overlap < 0.0f)
            return std::nullopt; // found a separating axis

        if (overlap < best_overlap) {
            best_overlap = overlap;
            best_axis = distance < 0.0f ? -axis : axis;
        }
    }
    return std::make_pair(best_axis, best_overlap);
}

// Cancels (restitution 0) or reflects (restitution > 0) the component of
// velocity pointing toward the other body along the collision normal —
// `toward` must already point from this entity to the other one.
void cancel_velocity_toward(physics::Velocity &velocity, glm::vec2 toward, float restitution)
{
    glm::vec2 v = velocity.vector();
    float const along = glm::dot(v, toward);
    if (along <= 0.0f)
        return;
    v -= toward * along * (1.0f + restitution);
    velocity.set(v, glm::length(v));
}

// Only runs when both sides carry a RigidBody: pushes whichever side(s)
// are dynamic apart along the collision normal (split evenly if both are
// dynamic, full correction if only one is), then cancels/reflects each
// dynamic side's velocity component pointing into the other body.
void resolve_rigid_bodies(Entry &a, Entry &b, glm::vec2 const& normal, float depth)
{
    if (!a.rigid_body || !b.rigid_body)
        return;

    bool const a_dynamic = !a.rigid_body->is_static && a.transform;
    bool const b_dynamic = !b.rigid_body->is_static && b.transform;
    if (!a_dynamic && !b_dynamic)
        return;

    float const share_a = (a_dynamic && b_dynamic) ? 0.5f : (a_dynamic ? 1.0f : 0.0f);
    float const share_b = (a_dynamic && b_dynamic) ? 0.5f : (b_dynamic ? 1.0f : 0.0f);

    if (a_dynamic)
        a.transform->set_local_position(a.transform->get_local_position() - Vec3{normal * (depth * share_a), 0.0f});
    if (b_dynamic)
        b.transform->set_local_position(b.transform->get_local_position() + Vec3{normal * (depth * share_b), 0.0f});

    if (a_dynamic && a.velocity)
        cancel_velocity_toward(*a.velocity, normal, a.rigid_body->restitution);
    if (b_dynamic && b.velocity)
        cancel_velocity_toward(*b.velocity, -normal, b.rigid_body->restitution);
}

}

void CollisionSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    auto events = sys_con.event<physics::CollisionEvent>();
    if (!events.is_valid())
        return;

    std::vector<Entry> entries;
    entries.reserve(_last_entry_count);

    // sparse_array<T>::operator[] (what get<T>() calls under the hood)
    // grows its backing vector on demand the first time it sees a given
    // entity id (SparseArray.tpp's ensure_size) — which can reallocate
    // it. The loop below takes pointers into GlobalTransform/Velocity/
    // RigidBody/Transform storage and keeps them around past that same
    // entity's own iteration (in Entry, used again all the way through
    // resolve_rigid_bodies), so reaching a later entity's storage for the
    // first time would silently invalidate an earlier entity's
    // already-cached pointer even in this single-threaded loop. Touching
    // every entity's slot once here — before any pointer below is taken —
    // forces all four vectors to their final size for this frame up
    // front, so nothing after this point can still trigger a
    // reallocation.
    //
    // This loop and the pair-resolution one below were both measured
    // against dispatching per-entity across threads at this engine's
    // actual scale (a few hundred entities, a few hundred candidate pairs
    // at most) and lost badly — 5x to 250x slower, dispatch overhead
    // (lock + queue + condition_variable wake per task) dwarfing
    // arithmetic this cheap. See MovementSystem's identical note. Plain
    // sequential loops it is.
    for (auto [entity, collider] : sys_con.query<physics::Collider2D>()) {
        (void)collider;
        sys_con.get<ecs::GlobalTransform>(entity);
        sys_con.get<physics::Velocity>(entity);
        sys_con.get<physics::RigidBody>(entity);
        sys_con.get<ecs::Transform>(entity);
    }

    for (auto [entity, collider] : sys_con.query<physics::Collider2D>())
    {
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global)
            continue;

        // Read the rotated unit axes straight from the matrix's own basis
        // columns instead of GlobalTransform::get_rotation() (scale
        // extraction -> quat_cast -> eulerAngles -> degrees, then back
        // through radians -> cos/sin here) — matrix[0]/matrix[1] already
        // *are* the rotated X/Y axes, just scaled; normalizing removes
        // that scale and gives the exact same axis_x/axis_y, ~16x cheaper
        // (verified: both bit-for-bit interchangeable within float
        // precision, and no eulerAngles gimbal-lock branching to worry
        // about since this only ever needs the axes, never the angle
        // itself).
        glm::vec2 const axis_x = glm::normalize(glm::vec2(global->matrix[0]));
        glm::vec2 const axis_y = glm::normalize(glm::vec2(global->matrix[1]));
        glm::vec2 const position{ global->matrix[3][0], global->matrix[3][1] };

        auto &velocity_opt = sys_con.get<physics::Velocity>(entity);
        auto &rigid_body_opt = sys_con.get<physics::RigidBody>(entity);
        auto &transform_opt = sys_con.get<ecs::Transform>(entity);

        glm::vec2 sweep_position = position;
        glm::vec2 sweep_half_extents = collider.half_extents;

        if (velocity_opt) {
            // Recenter on the midpoint of this frame's travel and inflate
            // by half the distance traveled, projected onto the box's own
            // axes — the resulting box bounds the whole path swept this
            // frame, not just the entity's end-of-frame position.
            glm::vec2 const travel = velocity_opt->vector() * dt;
            sweep_position = position - travel * 0.5f;
            sweep_half_extents.x += std::abs(glm::dot(travel, axis_x)) * 0.5f;
            sweep_half_extents.y += std::abs(glm::dot(travel, axis_y)) * 0.5f;
        }

        entries.push_back({
            entity,
            position,
            sweep_position,
            sweep_half_extents,
            axis_x,
            axis_y,
            collider.channels,
            velocity_opt ? &*velocity_opt : nullptr,
            rigid_body_opt ? &*rigid_body_opt : nullptr,
            transform_opt ? &*transform_opt : nullptr,
        });
    }

    // Computed locally, then published in one call — two concurrent Game
    // systems sharing only this resource (no component) are no longer
    // serialized by the scheduler, so a "clear() then send() in a loop"
    // sequence could be observed mid-update by consumers. See
    // ecs::Event<T>::replace.
    std::vector<physics::CollisionEvent> new_events;
    std::size_t candidate_pairs = 0;
    new_events.reserve(_last_event_count);
    _last_entry_count = entries.size();

    if (!entries.empty()) {
        std::unordered_map<ecs::entity, std::size_t> index_of;
        index_of.reserve(entries.size());
        for (std::size_t i = 0; i < entries.size(); ++i)
            index_of.emplace(entries[i].entity, i);

        // Read-only: MovementSystem rebuilt this same frame's grid
        // already (see its own comment). index_of.find() rather than
        // .at() — this engine always creates Transform+GlobalTransform
        // together for a positioned entity, so the grid (built from
        // Transform there) and `entries` (built from GlobalTransform
        // here) should always agree on which entities exist, but a
        // lookup miss failing this pair silently beats an uncaught
        // exception taking the whole frame down if that invariant were
        // ever broken.
        auto grid = sys_con.resource<physics::SpatialGrid>();
        grid->for_each_pair([&](ecs::entity a_entity, ecs::entity b_entity) {
            ++candidate_pairs;
            auto const it_a = index_of.find(a_entity);
            auto const it_b = index_of.find(b_entity);
            if (it_a == index_of.end() || it_b == index_of.end())
                return;
            std::size_t const i = it_a->second;
            std::size_t const j = it_b->second;

            // Same idea as Unity's collision layers: two Collider2D only
            // interact at all if they share a channel bit.
            if ((entries[i].channels & entries[j].channels) == 0)
                return;

            auto const mtv = obb_mtv(entries[i], entries[j]);
            if (!mtv)
                return;

            new_events.push_back({ entries[i].entity, entries[j].entity });
            resolve_rigid_bodies(entries[i], entries[j], mtv->first, mtv->second);
        });
    }

    _last_event_count = new_events.size();

    auto stats = sys_con.resource<physics::CollisionStats>();
    if (stats.is_valid()) {
        stats->candidate_pairs = candidate_pairs;
        stats->collisions = new_events.size();
    }
    events->replace(std::move(new_events));
}

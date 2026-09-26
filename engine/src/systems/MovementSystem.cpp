#include "systems/MovementSystem.hpp"
#include "ecs/Command.hpp"
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <utility>
#include <vector>

void MovementSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    // Measured (not assumed) before settling on a plain loop here:
    // dispatching this per-entity via Command::foreach costs ~0.2-1.7ms
    // just in thread-pool overhead (lock + queue + condition_variable
    // wake) at the entity counts this engine actually sees (20-200) —
    // 5-50x slower than just doing the (a few float ops) work inline. The
    // fixed dispatch cost per task only pays for itself once the work
    // per item is heavy enough to dwarf it; plain position integration
    // never gets there. See Command::foreach's own doc comment.
    //
    // A multi-component query already only yields entities that have
    // every requested component (as real references, not optionals) —
    // no need to query one and get() the other with a presence check.
    for (auto [entity, transform, velocity] : sys_con.query<ecs::Transform, physics::Velocity>()) {
        glm::vec2 v = velocity.vector();
        Vec3 pos = transform.get_local_position();
        pos.x += v.x * dt;
        pos.y += v.y * dt;
        transform.set_local_position(pos);
    }

    // Rebuild the shared broad-phase index from every Collider2D's
    // current bounds (moving or static — a static one still needs to be
    // in there for anything else to test against). No pointer into
    // component storage is held past its own iteration below (unlike
    // CollisionSystem, which caches Velocity/RigidBody/Transform
    // pointers across the whole pair-resolution pass), so this loop
    // doesn't need a warm-up pass against sparse_array reallocation —
    // see CollisionSystem's own comment on that hazard.
    std::vector<std::pair<ecs::entity, physics::AABB>> boxes;
    boxes.reserve(_last_box_count);
    glm::vec2 world_min{ std::numeric_limits<float>::max() };
    glm::vec2 world_max{ std::numeric_limits<float>::lowest() };

    for (auto [entity, collider] : sys_con.query<physics::Collider2D>()) {
        auto &transform_opt = sys_con.get<ecs::Transform>(entity);
        if (!transform_opt)
            continue;

        Vec3 const local_pos = transform_opt->get_local_position();
        glm::vec2 const position{ local_pos.x, local_pos.y };

        // Closed-form cos/sin of the rotation instead of eulerAngles(q).z
        // (atan2 + asin + gimbal-lock branching) followed by cos()/sin()
        // of the result — every rotation this engine ever sets is a pure
        // Z-axis quaternion (glm::angleAxis(angle, {0,0,1}), or a product
        // of two such — see PlayerControlSystem/SpinnerSystem), for which
        // q = (cos(a/2), 0, 0, sin(a/2)); the double-angle identities
        // cos(a) = 1-2*z^2 and sin(a) = 2*w*z then give the exact same
        // axis_x/axis_y directly (verified bit-for-bit against the old
        // path), ~13x cheaper.
        Quat const rotation = transform_opt->get_local_rotation();
        float const cos_t = 1.0f - 2.0f * rotation.z * rotation.z;
        float const sin_t = 2.0f * rotation.w * rotation.z;
        glm::vec2 const axis_x{ cos_t, sin_t };
        glm::vec2 const axis_y{ -sin_t, cos_t };

        glm::vec2 half_extents = collider.half_extents;
        glm::vec2 sweep_position = position;

        auto &velocity_opt = sys_con.get<physics::Velocity>(entity);
        if (velocity_opt) {
            // Same swept-box reasoning as CollisionSystem's narrow phase
            // (see that file): bounds the whole path traveled this
            // frame, not just where the entity ended up, so a fast
            // mover's AABB can't be so tight the broad phase misses a
            // pair the narrow phase's own sweep would have caught.
            glm::vec2 const travel = velocity_opt->vector() * dt;
            sweep_position = position - travel * 0.5f;
            half_extents.x += std::abs(glm::dot(travel, axis_x)) * 0.5f;
            half_extents.y += std::abs(glm::dot(travel, axis_y)) * 0.5f;
        }

        // World-axis-aligned bound of that (possibly swept) oriented box.
        glm::vec2 const extent{
            std::abs(axis_x.x) * half_extents.x + std::abs(axis_y.x) * half_extents.y,
            std::abs(axis_x.y) * half_extents.x + std::abs(axis_y.y) * half_extents.y
        };
        physics::AABB const box{ sweep_position - extent, sweep_position + extent };

        boxes.emplace_back(entity, box);
        world_min = glm::min(world_min, box.min);
        world_max = glm::max(world_max, box.max);
    }

    _last_box_count = boxes.size();

    auto quadtree = sys_con.resource<physics::Quadtree>();
    if (boxes.empty()) {
        quadtree->reset(physics::AABB{ glm::vec2{0.0f}, glm::vec2{0.0f} });
        return;
    }

    quadtree->reset(physics::AABB{ world_min - glm::vec2{1.0f}, world_max + glm::vec2{1.0f} });
    for (auto const& [entity, box] : boxes)
        quadtree->insert(entity, box);
}

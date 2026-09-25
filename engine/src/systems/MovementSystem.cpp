#include "systems/MovementSystem.hpp"
#include "ecs/Command.hpp"
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <utility>
#include <vector>

void MovementSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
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
    glm::vec2 world_min{ std::numeric_limits<float>::max() };
    glm::vec2 world_max{ std::numeric_limits<float>::lowest() };

    for (auto [entity, collider] : sys_con.query<physics::Collider2D>()) {
        auto &transform_opt = sys_con.get<ecs::Transform>(entity);
        if (!transform_opt)
            continue;

        Vec3 const local_pos = transform_opt->get_local_position();
        glm::vec2 const position{ local_pos.x, local_pos.y };
        float const rotation_rad = glm::eulerAngles(transform_opt->get_local_rotation()).z;
        glm::vec2 const axis_x{ std::cos(rotation_rad), std::sin(rotation_rad) };
        glm::vec2 const axis_y{ -std::sin(rotation_rad), std::cos(rotation_rad) };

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

    auto quadtree = sys_con.resource<physics::Quadtree>();
    if (boxes.empty()) {
        quadtree->reset(physics::AABB{ glm::vec2{0.0f}, glm::vec2{0.0f} });
        return;
    }

    quadtree->reset(physics::AABB{ world_min - glm::vec2{1.0f}, world_max + glm::vec2{1.0f} });
    for (auto const& [entity, box] : boxes)
        quadtree->insert(entity, box);
}

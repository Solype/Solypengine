#include "nativesytems/CollisionSystem.hpp"
#include "ecs/Command.hpp"
#include <array>
#include <cmath>
#include <vector>

namespace {

struct Entry {
    ecs::entity entity;
    glm::vec2 position;
    glm::vec2 half_extents;
    glm::vec2 axis_x; // the box's own local axes, already rotated into
    glm::vec2 axis_y; // world space (unit vectors)
};

// Separating-axis theorem for two oriented boxes: no overlap iff some
// axis (here, each box's own local X/Y) separates their projections. Only
// 4 axes need checking for box-vs-box (unlike a general convex polygon),
// since each box contributes two perpendicular candidate axes.
bool obb_overlap(Entry const& a, Entry const& b)
{
    glm::vec2 const d = b.position - a.position;
    std::array<glm::vec2, 4> const axes{ a.axis_x, a.axis_y, b.axis_x, b.axis_y };

    for (glm::vec2 const& axis : axes) {
        float const radius_a = a.half_extents.x * std::abs(glm::dot(a.axis_x, axis))
            + a.half_extents.y * std::abs(glm::dot(a.axis_y, axis));
        float const radius_b = b.half_extents.x * std::abs(glm::dot(b.axis_x, axis))
            + b.half_extents.y * std::abs(glm::dot(b.axis_y, axis));

        if (std::abs(glm::dot(d, axis)) > radius_a + radius_b)
            return false; // found a separating axis
    }
    return true;
}

}

void CollisionSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto events = sys_con.event<physics::CollisionEvent>();
    if (!events.is_valid())
        return;

    std::vector<Entry> entries;

    for (auto [entity, collider] : sys_con.query<physics::Collider2D>())
    {
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global)
            continue;

        float const rotation_rad = glm::radians(global->get_rotation().z);
        glm::vec2 const axis_x{ std::cos(rotation_rad), std::sin(rotation_rad) };
        glm::vec2 const axis_y{ -std::sin(rotation_rad), std::cos(rotation_rad) };

        entries.push_back({
            entity,
            { global->matrix[3][0], global->matrix[3][1] },
            collider.half_extents,
            axis_x,
            axis_y
        });
    }

    // Computed locally, then published in one call — two concurrent Game
    // systems sharing only this resource (no component) are no longer
    // serialized by the scheduler, so a "clear() then send() in a loop"
    // sequence could be observed mid-update by DemoCollisionSystem. See
    // ecs::Event<T>::replace.
    std::vector<physics::CollisionEvent> new_events;

    for (std::size_t i = 0; i < entries.size(); ++i) {
        for (std::size_t j = i + 1; j < entries.size(); ++j) {
            if (obb_overlap(entries[i], entries[j]))
                new_events.push_back({ entries[i].entity, entries[j].entity });
        }
    }

    events->replace(std::move(new_events));
}

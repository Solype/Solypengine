#include "nativesytems/CollisionSystem.hpp"
#include "ecs/Command.hpp"
#include <cmath>
#include <vector>

namespace {

bool aabb_overlap(glm::vec2 pos_a, glm::vec2 half_a, glm::vec2 pos_b, glm::vec2 half_b)
{
    return std::abs(pos_a.x - pos_b.x) <= (half_a.x + half_b.x)
        && std::abs(pos_a.y - pos_b.y) <= (half_a.y + half_b.y);
}

struct Entry {
    ecs::entity entity;
    glm::vec2 position;
    glm::vec2 half_extents;
};

}

void CollisionSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto events = sys_con.resource<ecs::Event<physics::CollisionEvent>>();
    if (events.is_valid())
        events.get()->clear();

    std::vector<Entry> entries;

    for (auto [entity, collider] : sys_con.query<physics::Collider2D>())
    {
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global)
            continue;

        entries.push_back({ entity, { global->matrix[3][0], global->matrix[3][1] }, collider.half_extents });
    }

    if (!events.is_valid())
        return;

    for (std::size_t i = 0; i < entries.size(); ++i) {
        for (std::size_t j = i + 1; j < entries.size(); ++j) {
            if (aabb_overlap(entries[i].position, entries[i].half_extents, entries[j].position, entries[j].half_extents))
                events.get()->send({ entries[i].entity, entries[j].entity });
        }
    }
}

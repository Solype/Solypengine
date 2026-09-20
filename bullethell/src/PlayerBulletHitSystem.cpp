#include "PlayerBulletHitSystem.hpp"
#include "ecs/Command.hpp"
#include <unordered_set>

void PlayerBulletHitSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto events = sys_con.event<physics::CollisionEvent>();
    auto stats = sys_con.resource<bullethell::Stats>();
    if (!events.is_valid() || !stats.is_valid())
        return;

    // Deletion is deferred (Command::flush() runs at end of frame), so an
    // entity stays "valid" for the rest of this loop even after we've
    // queued its deletion — track what we've already consumed this frame
    // so two bullets hitting the same enemy in one frame don't double-
    // count the kill.
    std::unordered_set<ecs::entity> consumed;

    for (auto const& hit : events->read()) {
        for (auto const& [a, b] : { std::pair{hit.entity_a, hit.entity_b}, std::pair{hit.entity_b, hit.entity_a} }) {
            if (consumed.contains(a) || consumed.contains(b))
                continue;

            auto &bullet = sys_con.get<bullethell::PlayerBullet>(a);
            auto &enemy = sys_con.get<bullethell::Enemy>(b);
            if (!bullet || !enemy)
                continue;

            command.delete_entity(a);
            command.delete_entity(b);
            consumed.insert(a);
            consumed.insert(b);
            stats->kills += 1;
            break;
        }
    }
}

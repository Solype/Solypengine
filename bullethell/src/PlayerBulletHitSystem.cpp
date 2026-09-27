#include "PlayerBulletHitSystem.hpp"
#include "ecs/Command.hpp"
#include <algorithm>
#include <vector>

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
    // count the kill. A plain vector + linear scan rather than a hash
    // set: this is at most a couple of entities per frame in practice
    // (bounded by how many pairs actually involve a PlayerBullet+Enemy
    // this frame), well below where hashing would ever pay for itself.
    std::vector<ecs::entity> consumed;

    for (auto const& hit : events->read()) {
        for (auto const& [a, b] : { std::pair{hit.entity_a, hit.entity_b}, std::pair{hit.entity_b, hit.entity_a} }) {
            bool const already_consumed = std::find(consumed.begin(), consumed.end(), a) != consumed.end()
                || std::find(consumed.begin(), consumed.end(), b) != consumed.end();
            if (already_consumed)
                continue;

            auto &bullet = sys_con.get<bullethell::PlayerBullet>(a);
            auto &enemy = sys_con.get<bullethell::Enemy>(b);
            // Already dying from an earlier frame's hit: its collider
            // removal is deferred to the end of that frame, so it can
            // still show up here once more — not a second kill.
            if (!bullet || !enemy || sys_con.get<bullethell::Dying>(b))
                continue;

            command.delete_entity(a);
            command.remove_component<physics::Collider2D>(b);
            command.remove_component<physics::RigidBody>(b);
            command.add_component(b, bullethell::Dying{ bullethell::kCorpseDuration });
            consumed.push_back(a);
            consumed.push_back(b);
            stats->kills += 1;
            break;
        }
    }
}

#include "MarkerCleanupSystem.hpp"
#include "ecs/Command.hpp"

MarkerCleanupSystem::MarkerCleanupSystem(ecs::entity player)
    : _player(player)
{
}

void MarkerCleanupSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto events = sys_con.event<physics::CollisionEvent>();
    if (!events.is_valid())
        return;

    for (auto const& hit : events->read()) {
        if (hit.entity_a != _player && hit.entity_b != _player)
            continue;

        ecs::entity other = (hit.entity_a == _player) ? hit.entity_b : hit.entity_a;

        auto &marker = sys_con.get<game::ClickMarker>(other);
        if (marker)
            command.delete_entity(other);
    }
}

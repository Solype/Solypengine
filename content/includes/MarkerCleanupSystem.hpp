#pragma once

#include "ClickMarker.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Event.hpp"
#include "physics/CollisionEvent.hpp"

// Deletes a click-spawned marker rectangle when the player touches it —
// reads the same CollisionEvent stream ScoreSystem does, but only acts on
// pairs involving the player and an entity tagged ClickMarker.
class MarkerCleanupSystem : public ecs::BaseSystem<
    ecs::Components<game::ClickMarker>,
    ecs::Resources<>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    explicit MarkerCleanupSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};

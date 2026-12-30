#pragma once

#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "NetPlayers.hpp"
#include "ecs/Declare.hpp"
#include "ecs/Entity.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"

// Walks every landed Enemy toward the nearest player's current position
// (setting its physics::RigidBody3D horizontal velocity — the 3D physics
// does the moving, keeps the pack from overlapping, and lets it shove
// crates around) and turns it to face that player, has each one fire an
// EnemyBullet aimed the same way on its own timer (playing its punch
// clip, then back to walking), and deletes any enemy that ends up way
// outside the arena (shouldn't happen in normal play, since it's always
// heading for a player — just a safety net). Skips enemies still
// falling in or already dying. Online, the players are everyone's (see
// live_player_positions). Frozen entirely while the world isn't running
// (see world_running).
SYSTEM(EnemyAISystem,
    ecs::Components<ecs::RdComp<bullethell::Dying, bullethell::PlayerAvatar, bullethell::Health>,
        ecs::RWComp<ecs::Transform, bullethell::Enemy, physics::RigidBody3D, components3d::SkeletalAnimation>>,
    ecs::Resources<bullethell::GameFlow>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

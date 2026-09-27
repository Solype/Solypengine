#pragma once

#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"

// Walks every landed Enemy toward the player's current position (setting
// its physics::RigidBody3D horizontal velocity — the 3D physics does the
// moving, keeps the pack from overlapping, and lets it shove crates
// around) and turns it to face the player, has each one fire an
// EnemyBullet aimed the same way on its own timer (playing its punch
// clip, then back to walking), and deletes any enemy that ends up way
// outside the arena (shouldn't happen in normal play, since it's always
// heading for the player — just a safety net). Skips enemies still
// falling in or already dying. Frozen entirely outside GameFlow's Playing
// phase.
class EnemyAISystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, bullethell::Enemy, bullethell::Dying, physics::RigidBody3D, components3d::SkeletalAnimation>,
    ecs::Resources<bullethell::GameFlow>
> {
public:
    explicit EnemyAISystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};

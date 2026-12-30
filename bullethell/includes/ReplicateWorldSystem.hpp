#pragma once

#include "ArenaControls.hpp"
#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Prop.hpp"
#include "Stats.hpp"
#include "ecs/Declare.hpp"
#include "net/Replication.hpp"

namespace bullethell {

// Server, every tick: marks what it creates for replication (robots,
// bullets, props: they're made the same way solo), and keeps the
// ArenaState entity up to date with the scores and the night.
SYSTEM(ReplicateWorldSystem,
    ecs::Components<ecs::RdComp<Enemy, PlayerBullet, EnemyBullet, Prop, net::Replicated>, ecs::RWComp<ArenaState>>,
    ecs::Resources<Stats, ArenaControls>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}

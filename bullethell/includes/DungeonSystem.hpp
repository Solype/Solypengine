#pragma once

#include "ArenaControls.hpp"
#include "Avatar.hpp"
#include "Dungeon.hpp"
#include "Enemy.hpp"
#include "Prop.hpp"
#include "components/Collider3D.hpp"
#include "components/GlobalTransform.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "ecs/Declare.hpp"
#include "graphics/components3d.hpp"
#include "net/Replication.hpp"

namespace bullethell {

// Everywhere (solo, server, clients): when ArenaControls::dungeon_seed
// isn't the Dungeon's that is built, takes its walls down and builds the
// new one's. Where the world is simulated, the players that were in there
// go back to their start, and the robots are gone: a wall could have come
// up on them.
SYSTEM(DungeonSystem,
    ecs::Components<ecs::RdComp<DungeonPiece, PlayerAvatar, Enemy, net::Owner, ecs::GlobalTransform, physics::Collider3D, components3d::CuboidChunk, components3d::Text3D>,
        ecs::RWComp<ecs::Transform, physics::RigidBody3D>>,
    ecs::Resources<ArenaControls, Dungeon>)
{
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}

#pragma once

#include "ArenaControls.hpp"
#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Prop.hpp"
#include "Stats.hpp"
#include "World.hpp"
#include "components/GlobalTransform.hpp"
#include "components/components2d.hpp"
#include "ecs/Declare.hpp"
#include "graphics/components3d.hpp"

namespace bullethell {

// Client, every frame (after the snapshot is applied): gives the copies
// what the server's originals are drawn with — the robot's model and its
// marker, the bullets' spheres, the props' shapes — and takes the scores
// and the night from the ArenaState copy.
SYSTEM(WorldVisualSystem,
    ecs::Components<ecs::RdComp<Enemy, PlayerBullet, EnemyBullet, PropLook, ArenaState, ecs::GlobalTransform, components3d::MeshRenderer, components3d::Sphere3D,
        components3d::Cuboid, components3d::Material, components3d::NotOccluding, components2d::Text, components2d::WorldAnchor>,
        ecs::RWComp<>>,
    ecs::Resources<World, Stats, ArenaControls>)
{
    static void setup(ecs::SystemSetup& setup);
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}

#pragma once

#include "Enemy.hpp"
#include "World.hpp"
#include "ecs/Declare.hpp"
#include "graphics/components3d.hpp"

// Plays out a killed enemy (see Dying): the first frame it switches it to
// its death clip and gives it the dissolve shader
// (bullethell/shaders/dissolve.fs, through a components3d::Material);
// then drives the dissolve's progress until the corpse is fully gone and
// deleted (not on a client: its copy goes when the server deletes the
// original). dt-driven, so it freezes along with everything else while the
// game is paused.
SYSTEM(EnemyDeathSystem,
    ecs::Components<ecs::RdComp<>, ecs::RWComp<bullethell::Dying, components3d::SkeletalAnimation, components3d::Material>>,
    ecs::Resources<bullethell::World>)
{
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

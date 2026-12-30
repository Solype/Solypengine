#pragma once

#include "ArenaControls.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Stats.hpp"
#include "World.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "ecs/Declare.hpp"

// The arena's diegetic UI: information shown in the world itself rather
// than on the flat HUD (HudSystem).
//
// - A security camera (a components3d::Camera rendering into a render
//   target, assets::RenderTargetAsset) slowly panning over the start area.
//   Its feed plays on a monitor next to the start (a Fixed
//   components3d::Billboard) and on the crate at the top of the pyramid
//   (components3d::Material::texture), with a 2D overlay drawn into the
//   same target (components2d::CanvasTarget): the camera's name, a
//   blinking REC and the kill count.
// - Signs floating in the world (components3d::Text3D): over the
//   pyramid, over the monitor.
// - A marker over each enemy, on the HUD but pinned to the robot
//   (components2d::WorldAnchor, added by EnemySpawnSystem) — shown only
//   while playing.
//
// The entities are created once (create_diegetic), with a scene that has them; every
// frame this pans the camera and rewrites the overlay.
SYSTEM(DiegeticSystem,
    ecs::Components<ecs::RdComp<bullethell::Enemy, bullethell::Dying>, ecs::RWComp<ecs::Transform, components2d::Text, components2d::Circle>>,
    ecs::Resources<bullethell::World, bullethell::Stats, bullethell::GameFlow, bullethell::ArenaControls>)
{
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }

private:
    float _time = 0.0f;
    float _pan_time = 0.0f;
};

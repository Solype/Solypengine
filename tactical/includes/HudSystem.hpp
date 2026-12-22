#pragma once

#include "Level.hpp"
#include "components/RigidBody3D.hpp"
#include "components/components2d.hpp"
#include "input/PlayerInput.hpp"
#include "ui/Components.hpp"
#include "ui/Values.hpp"

// What of the HUD changes at every frame (Hud.hpp): the crosshair opening as
// the player moves or shoots, the hit marker, where it hurts from, who is
// still up, the color of what the robots know.
SYSTEM(HudSystem,
    ecs::Components<ecs::Transform, ui::Box, components2d::Rect, components2d::Text, input::PlayerInput, physics::RigidBody3D, tactical::Weapon,
        tactical::Health, tactical::Soldier, tactical::Crosshair, tactical::Reticle, tactical::HurtOverlay, tactical::HudPip,
        tactical::ShownWhen, tactical::HitMarker, tactical::HurtMark, tactical::StealthPill>,
    ecs::Resources<tactical::Level, ui::Values>)
{
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

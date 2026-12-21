#pragma once

#include "Level.hpp"
#include "components/components2d.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"
#include "ui/Components.hpp"

// The view follows the mouse at every frame; narrower down the sights, tilted when
// leaning.
SYSTEM(ViewSystem,
    ecs::Components<components3d::Camera, ecs::DrawnRotation, input::PlayerInput, tactical::Weapon, tactical::Crosshair, tactical::Reticle, tactical::Health, tactical::Stance, tactical::HurtOverlay, components2d::Rect, ui::Box>,
    ecs::Resources<tactical::Level>)
{
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

#pragma once

#include "Level.hpp"
#include "components/components2d.hpp"
#include "graphics/Environment.hpp"
#include "graphics/components3d.hpp"
#include "input/InputBindings.hpp"
#include "input/PlayerInput.hpp"
#include "ui/Components.hpp"

// The view follows the mouse at every frame; narrower and slower down the
// sights, tilted when leaning.
SYSTEM(ViewSystem,
    ecs::Components<components3d::Camera, ecs::DrawnRotation, input::PlayerInput, input::InputBindings, tactical::Weapon, tactical::Stance, tactical::Lamp, components3d::Light>,
    ecs::Resources<tactical::Level, renderer::Environment>)
{
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

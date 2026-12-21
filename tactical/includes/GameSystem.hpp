#pragma once

#include "Level.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputBindings.hpp"
#include "ui/Values.hpp"

// The pause, another building, the clock, and what the screen says.
SYSTEM(GameSystem,
    ecs::Components<ecs::Transform, input::InputBindings, tactical::Weapon, tactical::Health, tactical::Soldier>,
    ecs::Resources<tactical::Level, net::Network, ecs::EngineState, renderer::WindowInfo, input::ButtonInput<input::KeyCode>, ui::Values>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

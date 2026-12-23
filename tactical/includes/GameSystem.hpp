#pragma once

#include "Level.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/MouseButton.hpp"
#include "input/InputBindings.hpp"
#include "ui/Values.hpp"

// What the pause stops, another building, the clock, and what the screen says.
SYSTEM(GameSystem,
    ecs::Components<ecs::Transform, input::InputBindings, tactical::Weapon, tactical::Health, tactical::Soldier>,
    ecs::Resources<tactical::Level, net::Network, ecs::EngineState, renderer::WindowInfo, input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>, ui::Values>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

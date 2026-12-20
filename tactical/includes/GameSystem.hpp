#pragma once

#include "Level.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputBindings.hpp"
#include "ui/Values.hpp"

// The pause, another building, the clock, and what the screen says.
SYSTEM(GameSystem,
    ecs::Components<input::InputBindings, tactical::Weapon>,
    ecs::Resources<tactical::Level, ecs::EngineState, renderer::WindowInfo, input::ButtonInput<input::KeyCode>, ui::Values>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

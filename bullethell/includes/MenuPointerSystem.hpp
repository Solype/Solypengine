#pragma once

#include "GameFlow.hpp"
#include "ecs/Declare.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/InputEvents.hpp"

// Every frame (Update: the raw input events only last a frame): the mouse
// on menus — hovering an entry selects it, a left click on it is passed
// to GameFlowSystem (GameFlow::clicked) — and typing on the Join screen
// (characters and Backspace into GameFlow::address).
SYSTEM(MenuPointerSystem,
    ecs::Components<>,
    ecs::Resources<bullethell::GameFlow, renderer::WindowInfo>,
    ecs::Events<input::CursorMovedEvent, input::MouseButtonEvent, input::TextEvent, input::KeyEvent>)
{
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    float _cursor_x = -1.0f;
    float _cursor_y = -1.0f;
};

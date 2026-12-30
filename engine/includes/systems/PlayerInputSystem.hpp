#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputBindings.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include "input/PlayerInput.hpp"

// Fills the input::PlayerInput of every entity that has input::InputBindings
// from the keyboard and mouse, once per frame, after the renderer's input
// system and before the frame's ticks: bound keys and buttons set their
// bits, bound mouse axes move PlayerInput::axes. A key counts as held if
// it is down or was pressed since the last tick, so a tap shorter than a
// frame still reaches the simulation; so does a turn of the wheel.
class PlayerInputSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<input::PlayerInput, input::InputBindings>>,
    ecs::Resources<
        input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>,
        ecs::EngineState
    >,
    ecs::Events<input::CursorMovedEvent, input::MouseWheelEvent>
> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Input; }

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};

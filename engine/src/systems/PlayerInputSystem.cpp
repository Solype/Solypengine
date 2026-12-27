#include "systems/PlayerInputSystem.hpp"
#include <algorithm>

void PlayerInputSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    std::uint64_t next_tick = 0;
    if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid())
        next_tick = state->tick + 1;

    // Read once for every local player: this frame's motion, and where the
    // cursor ended up.
    float dx = 0.0f;
    float dy = 0.0f;
    bool cursor_seen = false;
    float x = 0.0f;
    float y = 0.0f;
    if (auto cursor = sys_con.event<input::CursorMovedEvent>(); cursor.is_valid()) {
        for (auto const& moved : cursor->read()) {
            dx += moved.dx;
            dy += moved.dy;
            x = moved.x;
            y = moved.y;
            cursor_seen = true;
        }
    }

    float turned = 0.0f;
    if (auto wheel = sys_con.event<input::MouseWheelEvent>(); wheel.is_valid())
        for (auto const& turn : wheel->read())
            turned += turn.y;

    auto keys = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    auto mouse = sys_con.resource<input::ButtonInput<input::MouseButton>>();

    for (auto [entity, player_input, bindings] : sys_con.query<input::PlayerInput, input::InputBindings>()) {
        player_input.tick = next_tick;
        if (!bindings.enabled) {
            // What is switched on stays on.
            player_input.buttons = bindings.toggled;
            // A key still down when it's enabled again isn't a new press.
            bindings.held_before = ~0u;
            bindings.wheel_held = 0;
            continue;
        }

        for (auto const& binding : bindings.mouse_axes) {
            if (binding.axis >= input::PlayerInput::kAxisCount)
                continue;
            float &value = player_input.axes[binding.axis];
            switch (binding.source) {
                case input::InputBindings::MouseAxis::MotionX: value += dx * binding.scale; break;
                case input::InputBindings::MouseAxis::MotionY: value += dy * binding.scale; break;
                // Only when the cursor moved: the event isn't sent otherwise.
                case input::InputBindings::MouseAxis::PositionX: if (cursor_seen) value = x * binding.scale; break;
                case input::InputBindings::MouseAxis::PositionY: if (cursor_seen) value = y * binding.scale; break;
            }
            auto const& range = bindings.axis_ranges[binding.axis];
            value = std::clamp(value, range.min, range.max);
        }

        std::uint32_t buttons = 0;
        if (keys.is_valid())
            for (auto const& binding : bindings.keys)
                if (keys->pressed(binding.key) || keys->just_pressed(binding.key))
                    buttons |= binding.bits;
        if (mouse.is_valid())
            for (auto const& binding : bindings.mouse_buttons)
                if (mouse->pressed(binding.button) || mouse->just_pressed(binding.button))
                    buttons |= binding.bits;
        // A tick has seen it since.
        if (bindings.wheel_tick != next_tick)
            bindings.wheel_held = 0;
        if (turned != 0.0f) {
            bindings.wheel_held |= turned > 0.0f ? bindings.wheel_up : bindings.wheel_down;
            bindings.wheel_tick = next_tick;
        }
        buttons |= bindings.wheel_held;
        bindings.toggled ^= buttons & ~bindings.held_before & bindings.toggles;
        bindings.held_before = buttons;
        player_input.buttons = (buttons & ~bindings.toggles) | bindings.toggled;
    }
}

#pragma once

#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include "input/PlayerInput.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace input {

// Put next to an input::PlayerInput to drive it from this machine's
// keyboard and mouse: the engine's PlayerInputSystem fills that
// PlayerInput every frame from these settings. It also marks the local
// player — an entity with a PlayerInput but no InputBindings is driven by
// something else (the network, a bot).
struct InputBindings {
    struct Key {
        KeyCode key;
        std::uint32_t bits;
    };
    struct Button {
        MouseButton button;
        std::uint32_t bits;
    };
    // Which mouse value feeds an axis. Motion sources add to the axis
    // (mouse-look: the axis is an angle that keeps turning), position
    // sources set it (aiming at the cursor).
    enum class MouseAxis { MotionX, MotionY, PositionX, PositionY };
    struct Axis {
        MouseAxis source;
        // Index into PlayerInput::axes.
        std::size_t axis;
        // Per pixel; negative inverts.
        float scale = 1.0f;
    };
    struct Range {
        float min = std::numeric_limits<float>::lowest();
        float max = std::numeric_limits<float>::max();
    };

    // Each held key or button sets its bits in PlayerInput::buttons. Bits
    // are the game's own (several keys may share one).
    std::vector<Key> keys;
    std::vector<Button> mouse_buttons;
    // Bits that turning the wheel away from the player, or toward them,
    // presses: until a tick has seen them.
    std::uint32_t wheel_up = 0;
    std::uint32_t wheel_down = 0;

    // Those of the bits that a press switches on, and the next one off,
    // instead of being held. `toggled`: which are on.
    std::uint32_t toggles = 0;
    std::uint32_t toggled = 0;
    // PlayerInputSystem's: what was held at the last frame.
    std::uint32_t held_before = 0;
    // Its own too: what the wheel presses, and the last tick before it did.
    std::uint32_t wheel_held = 0;
    std::uint64_t wheel_tick = 0;

    std::vector<Axis> mouse_axes;
    // Each axis is clamped to its range after the mouse moved it.
    std::array<Range, PlayerInput::kAxisCount> axis_ranges{};

    // false (menus, pause…): no button held, the mouse doesn't aim.
    bool enabled = true;
};

}

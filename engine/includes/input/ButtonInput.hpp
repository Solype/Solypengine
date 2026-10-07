#pragma once

#include <unordered_set>

namespace input {

// Aggregated button state, generic over the button type (KeyCode today,
// could be a MouseButton/GamepadButton enum later) — mirrors Bevy's
// ButtonInput<T>. Filled by one Input system per frame (see
// RaylibInputSystem), queried directly by any other system: no need for
// each consumer to track its own "held" set from raw events.
//
// just_pressed/just_released mean "since the last simulation tick", not
// "this frame": Core clears them after the first tick of a frame, so a
// Game system sees each edge exactly once even when a frame runs no tick
// or several. A per-frame system wanting this frame's edges reads the
// KeyEvent/MouseButtonEvent events instead.
template<typename T>
class ButtonInput {
public:
    void press(T button);
    void release(T button);

    // Clears just_pressed/just_released, keeps pressed as-is. Called by
    // Core once a tick has seen them (see above).
    void clear();

    bool pressed(T button) const;
    bool just_pressed(T button) const;
    bool just_released(T button) const;

private:
    std::unordered_set<T> _pressed;
    std::unordered_set<T> _just_pressed;
    std::unordered_set<T> _just_released;
};

}

#include "templates/ButtonInput.tpp"

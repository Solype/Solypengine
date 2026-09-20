#pragma once

#include <unordered_set>

namespace input {

// Aggregated button state, generic over the button type (KeyCode today,
// could be a MouseButton/GamepadButton enum later) — mirrors Bevy's
// ButtonInput<T>. Maintained by one system per frame (see
// RaylibInputSystem), queried directly by any other system: no need for
// each consumer to track its own "held" set from raw events.
template<typename T>
class ButtonInput {
public:
    void press(T button);
    void release(T button);

    // Called once per frame, before processing that frame's events —
    // clears just_pressed/just_released, keeps pressed as-is.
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

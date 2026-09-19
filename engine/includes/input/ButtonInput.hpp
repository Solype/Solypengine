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
    void press(T button)
    {
        if (_pressed.insert(button).second)
            _just_pressed.insert(button);
    }

    void release(T button)
    {
        if (_pressed.erase(button) > 0)
            _just_released.insert(button);
    }

    // Called once per frame, before processing that frame's events —
    // clears just_pressed/just_released, keeps pressed as-is.
    void clear()
    {
        _just_pressed.clear();
        _just_released.clear();
    }

    bool pressed(T button) const { return _pressed.contains(button); }
    bool just_pressed(T button) const { return _just_pressed.contains(button); }
    bool just_released(T button) const { return _just_released.contains(button); }

private:
    std::unordered_set<T> _pressed;
    std::unordered_set<T> _just_pressed;
    std::unordered_set<T> _just_released;
};

}

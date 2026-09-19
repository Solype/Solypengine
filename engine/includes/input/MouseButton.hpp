#pragma once

namespace input {

// Backend-agnostic mouse button codes, mirroring KeyCode — a rendering
// backend's Input system maps its own mouse button constants onto these.
enum class MouseButton {
    Left, Right, Middle, Side, Extra, Forward, Back,
};

}

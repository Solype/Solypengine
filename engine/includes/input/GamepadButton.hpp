#pragma once

namespace input {

// Backend-agnostic gamepad buttons, by place: South is A on an Xbox one, the
// cross on a PlayStation one.
enum class GamepadButton {
    South, East, West, North,
    Up, Down, Left, Right,
    LeftShoulder, RightShoulder, LeftTrigger, RightTrigger,
    Select, Start, Guide, LeftStick, RightStick,
};

}

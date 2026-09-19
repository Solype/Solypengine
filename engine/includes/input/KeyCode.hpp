#pragma once

namespace input {

// Backend-agnostic key codes. A rendering backend's Input system (e.g.
// RaylibInputSystem in graphics/) maps its own key constants onto these,
// so game code never needs to depend on which backend is loaded.
enum class KeyCode {
    Unknown = 0,

    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,

    Up, Down, Left, Right,

    Space, Enter, Escape, Tab,
    LeftShift, RightShift, LeftControl, RightControl,
};

}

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
    LeftShift, RightShift, LeftControl, RightControl, LeftAlt, RightAlt,
    Backspace, Delete, Insert, CapsLock,
    Home, End, PageUp, PageDown,

    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

    Kp0, Kp1, Kp2, Kp3, Kp4, Kp5, Kp6, Kp7, Kp8, Kp9,
    KpDecimal, KpDivide, KpMultiply, KpSubtract, KpAdd, KpEnter,

    Minus, Equal, LeftBracket, RightBracket, Backslash,
    Semicolon, Apostrophe, Comma, Period, Slash, Grave,

    Pause,

    // Many keyboards keep it to themselves. ThinkPads send it, on Linux.
    Fn,
};

}

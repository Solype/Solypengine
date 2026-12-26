#pragma once

#include "input/GamepadButton.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"

// Input event payloads, meant to flow through ecs::Event<T> resources
// (ecs::Event<KeyEvent>, ecs::Event<CursorMovedEvent>) rather than have
// game code poll a rendering backend's input functions directly.
namespace input {

// Raw press/release transitions, in KeyCode terms — backend-agnostic.
// Most gameplay code wants ButtonInput<KeyCode> instead (aggregated
// "is this held" state); this is for whoever needs the raw edges.
struct KeyEvent {
    KeyCode key;
    bool pressed;
};

// x/y: screen-space position. dx/dy: movement since last frame — the
// only meaningful part while the cursor is locked to the window
// (WindowInfo::CursorMode::Locked), where the position itself is a
// virtual, unbounded value rather than a spot on screen.
struct CursorMovedEvent {
    float x;
    float y;
    float dx = 0.0f;
    float dy = 0.0f;
};

// Same idea as KeyEvent, for mouse buttons. Most gameplay code wants
// ButtonInput<MouseButton> instead.
struct MouseButtonEvent {
    MouseButton button;
    bool pressed;
};

// How far the wheel turned since last frame, in notches: y up (away from the
// player), x to the right on those that have it. Some send parts of one.
struct MouseWheelEvent {
    float x;
    float y;
};

// Same idea as KeyEvent, for any gamepad plugged in.
struct GamepadButtonEvent {
    GamepadButton button;
    bool pressed;
};

// A character typed, as the keyboard layout and modifiers make it (an
// AZERTY "&" key with shift gives '1'): for text fields, where KeyEvent's
// physical keys aren't enough. Unicode code point.
struct TextEvent {
    char32_t codepoint;
};

}

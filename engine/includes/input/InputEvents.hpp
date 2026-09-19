#pragma once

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

struct CursorMovedEvent {
    float x;
    float y;
};

// Same idea as KeyEvent, for mouse buttons. Most gameplay code wants
// ButtonInput<MouseButton> instead.
struct MouseButtonEvent {
    MouseButton button;
    bool pressed;
};

}

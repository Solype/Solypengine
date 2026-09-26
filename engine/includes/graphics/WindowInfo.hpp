#pragma once

#include <string>

namespace renderer {

// Base resource describing the window a renderer backend should open.
// Emplaced by Core before Startup systems run; RaylibInitWindowSystem
// reads it to know what to pass to the backend's window creation call.
struct WindowInfo {
    int width;
    int height;
    std::string title;
    // Visible: normal OS pointer. Hidden: not drawn, still free to leave
    // the window. Locked: hidden AND confined to the window, reporting
    // only relative movement (CursorMovedEvent::dx/dy) — mouse-look.
    enum class CursorMode { Visible, Hidden, Locked };

    // Applied once, at window creation (RaylibInitWindowSystem) — a game
    // that wants to toggle it afterward (e.g. releasing the cursor on a
    // pause menu) needs its own system calling the backend directly, this
    // is only the initial state.
    CursorMode cursor_mode = CursorMode::Visible;
};

}

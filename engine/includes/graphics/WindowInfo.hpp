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
    // Applied once, at window creation (RaylibInitWindowSystem) — a game
    // that wants to toggle it afterward (e.g. showing the cursor again on
    // a pause menu) needs its own system calling the backend directly,
    // this is only the initial state.
    bool cursor_visible = true;
};

}

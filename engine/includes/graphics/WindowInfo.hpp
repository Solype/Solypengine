#pragma once

#include "graphics/Color.hpp"
#include <optional>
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

    // Applied by the render backend whenever it changes — set it from any
    // system at any time (e.g. Locked while playing, Visible on a pause
    // menu).
    CursorMode cursor_mode = CursorMode::Visible;

    // Wins over cursor_mode while set: a tool (the editor) needing the
    // pointer whatever the game asks for. Games leave it alone.
    std::optional<CursorMode> cursor_override = std::nullopt;

    // The one backends apply.
    CursorMode effective_cursor_mode() const { return cursor_override.value_or(cursor_mode); }

    // Whether Escape closes the window (the backend's default). Games that
    // use Escape themselves (pause menu) turn it off. Applied once, at
    // window creation.
    bool close_on_escape = true;

    // What each frame is cleared to before anything is drawn — the sky,
    // in a 3D scene.
    Color clear_color = Color::Black;
};

}

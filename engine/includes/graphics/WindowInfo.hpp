#pragma once

#include "graphics/Color.hpp"
#include <optional>
#include <string>

namespace renderer {

// Base resource describing the window a renderer backend should open.
// Emplaced by Core before Startup systems run; RaylibInitWindowSystem
// reads it to know what to pass to the backend's window creation call.
struct WindowInfo {
    // The size to open it with; then the one it has, kept up to date by the
    // renderer when the window is resized.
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

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // Wins over cursor_mode while set: a tool (the editor) needing the
    // pointer whatever the game asks for. Games leave it alone.
    std::optional<CursorMode> cursor_override = std::nullopt;
#endif

    // The one backends apply.
    CursorMode effective_cursor_mode() const
    {
#ifdef SOLYPENGINE_EDITOR_TOOLS
        return cursor_override.value_or(cursor_mode);
#else
        return cursor_mode;
#endif
    }

    // Whether Escape closes the window (the backend's default). Games that
    // use Escape themselves (pause menu) turn it off. Applied once, at
    // window creation.
    bool close_on_escape = true;

    // Whether the player can change the window's size. Applied once, at
    // window creation.
    bool resizable = true;

    // Over the whole monitor, without borders, whenever it is set.
    bool fullscreen = false;

    // Each frame waits for the screen's next refresh, whenever it is set.
    // EngineState::max_fps still applies: keep it above the screen's rate.
    bool vsync = false;

    // What each frame is cleared to before anything is drawn — the sky,
    // in a 3D scene.
    Color clear_color = Color::Black;

    // How large the 3D is drawn, 1: as the window. Written by the renderer, from
    // Environment::render_scale and render_fps.
    float render_scale = 1.0f;
};

}

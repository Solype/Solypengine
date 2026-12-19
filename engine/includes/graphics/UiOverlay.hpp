#pragma once

// Only for tools: left out of Release builds, with all that uses it.
#ifdef SOLYPENGINE_EDITOR_TOOLS

#include "graphics/CameraView.hpp"
#include "input/InputEvents.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

namespace renderer {

// Base resource through which a tool (the editor plugin) draws its own
// interface over the finished frame and gets the raw input, without
// knowing the renderer, nor the renderer knowing the tool: one writes
// triangles, the other draws them.
//
// A renderer that can't draw it (the ASCII one, or none at all) leaves
// `supported` off and ignores the rest.
struct UiOverlay {
    // --- Written by the renderer's Input system, every frame ---
    bool supported = false;
    // In pixels, what Vertex::position and Draw::clip are relative to.
    glm::vec2 display_size{ 0.0f, 0.0f };

    // This frame's input, sent here whether or not it's captured (below).
    struct Input {
        glm::vec2 cursor{ 0.0f, 0.0f };
        // Movement since last frame, which is all there is to go by while
        // the cursor is locked.
        glm::vec2 cursor_delta{ 0.0f, 0.0f };
        float wheel = 0.0f;
        std::vector<input::KeyEvent> keys;
        std::vector<input::MouseButtonEvent> buttons;
        std::vector<char32_t> text;
    };
    Input input;

    // --- Written by the tool ---
    // Captured input doesn't reach the game: no event, no ButtonInput, and
    // what it was holding is released. Applies from the next frame.
    bool capture_keyboard = false;
    bool capture_mouse = false;

    // The world seen from here instead of from the game's camera, while
    // set: a free camera. The renderer fills in the picture's size. Render
    // targets keep their own cameras.
    std::optional<CameraView> camera;
    // Without the 2D drawn on the screen (HUD, menus, WorldAnchors).
    bool hide_2d = false;
    // The screen's 2D drawn smaller, in this rectangle (x, y, width,
    // height), while set: what is around it stays visible. Without the
    // WorldAnchors, which belong to the full picture.
    std::optional<glm::vec4> frame_2d;
    // Without the distance fog.
    bool hide_fog = false;

    struct Vertex {
        glm::vec2 position;
        glm::vec2 uv; // in `atlas`
        std::uint32_t rgba; // red in the lowest byte
    };
    // A range of `indices` (triangles) cut to a rectangle (x0, y0, x1, y1).
    struct Draw {
        glm::vec4 clip;
        std::uint32_t first_index = 0;
        std::uint32_t index_count = 0;
    };
    // Drawn in order, again every frame until changed. Not textured by
    // anything but `atlas`.
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Draw> draws;

    // The one texture (fonts and shapes), 4 bytes per pixel. Bump `version`
    // after changing it: the renderer uploads it again.
    struct Atlas {
        int width = 0;
        int height = 0;
        std::vector<std::uint8_t> pixels;
        std::uint64_t version = 0;
    };
    Atlas atlas;

    void clear_draws()
    {
        vertices.clear();
        indices.clear();
        draws.clear();
    }
};

}

#endif

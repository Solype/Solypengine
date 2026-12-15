#pragma once

#include "graphics/UiOverlay.hpp"
#include <cstdint>

struct ImGuiContext;

namespace editor {

// Dear ImGui on one side, renderer::UiOverlay on the other: the overlay's
// input goes in, the frame's triangles come out. Owns the ImGui context.
class ImGuiBridge {
public:
    ImGuiBridge();
    ~ImGuiBridge();
    ImGuiBridge(ImGuiBridge const&) = delete;
    ImGuiBridge& operator=(ImGuiBridge const&) = delete;

    // `with_input` off: the interface is drawn but reacts to nothing (the
    // game has the input). `cursor_locked`: it has no position to speak
    // of, the last one stays.
    void begin_frame(renderer::UiOverlay const& overlay, float dt, bool with_input, bool cursor_locked);
    void end_frame(renderer::UiOverlay& overlay);

    // Forgets what is held: before not being fed for a while.
    void release_input();

private:
    ImGuiContext *_context;
    bool _atlas_sent = false;
};

}

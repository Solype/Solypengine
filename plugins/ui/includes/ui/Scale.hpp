#pragma once

#include <algorithm>
#include <glm/glm.hpp>

namespace ui {

// Resource: how big the interface is drawn. The screens are laid out for a
// window of `reference` pixels: in a bigger one all of it gets bigger, as much
// as its width and its height both allow; the longer one leaves more room (an
// ultra-wide window: on the sides). The game sets it in on_init:
//
//   reg.resource<ui::Scale>()->reference = { 1280.0f, 720.0f };
struct Scale {
    // 0, 0: a pixel is a pixel, whatever the window.
    glm::vec2 reference{ 0.0f, 0.0f };

    // Pixels of the window for one of a Box. Computed at every frame: what a
    // game places at a point of the window (Box::offset) is divided by it.
    float value = 1.0f;

    float in(glm::vec2 window) const
    {
        if (reference.x <= 0.0f || reference.y <= 0.0f || window.x <= 0.0f || window.y <= 0.0f)
            return 1.0f;
        return std::max(std::min(window.x / reference.x, window.y / reference.y), 0.1f);
    }
};

}

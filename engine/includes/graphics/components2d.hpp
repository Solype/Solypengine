#pragma once

#include <string>
#include <glm/glm.hpp>
#include "RenderId.hpp"
#include "Color.hpp"

namespace components2d {

struct Sprite {
    renderer::AssetId texture{0};
    renderer::ObjectRenderId render_handle{0};
    glm::vec2 origin{0.0f, 0.0f};
    renderer::Color tint = renderer::Color::White;
    int layer = 0;
};

struct Rect {
    glm::vec2 size{32.f, 32.f};
    renderer::ObjectRenderId render_handle{0};
    renderer::Color color = renderer::Color::White;
    int layer = 0;
};

struct Circle {
    float radius = 16.f;
    renderer::Color color = renderer::Color::White;
    int layer = 0;
};

struct Text {
    std::string content;
    renderer::AssetId font{0};
    renderer::ObjectRenderId render_handle{0};
    float size = 16.f;
    renderer::Color color = renderer::Color::White;
    int layer = 0;
};

struct Visibility {
    bool visible = true;
};

// A 2D camera. Position (the world point it looks at) comes from the
// entity's own GlobalTransform, like every other 2d component — and
// offset (the screen point that world position maps to) isn't camera
// state either, it's a viewport concern: the render system derives it
// from WindowInfo (screen center) rather than storing it here. Only one
// Camera2D should be `active` at a time; the render system uses the
// first active one it finds and falls back to plain screen space if none
// is active.
struct Camera2D {
    float rotation = 0.0f;
    float zoom = 1.0f;
    bool active = false;
};

} // namespace components2d

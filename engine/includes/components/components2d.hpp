#pragma once

#include <string>
#include <glm/glm.hpp>
#include "graphics/RenderId.hpp"
#include "graphics/Color.hpp"

namespace components2d {

struct Sprite {
    renderer::AssetId texture{0};
    glm::vec2 origin{0.0f, 0.0f};
    renderer::Color tint = renderer::Color::White;
};

// The sub-rectangle of a Sprite's texture to actually draw, in source
// pixels — lets one texture double as a sprite sheet. Absent: the render
// system draws the whole texture, same as before this existed. Set it
// directly for a static sub-sprite, or let SpriteAnimation drive it.
struct SpriteFrame {
    glm::vec2 offset{0.0f, 0.0f};
    glm::vec2 size{0.0f, 0.0f};
};

// Cycles a SpriteFrame through a sequence of equally-sized frames packed
// into a sprite sheet — a horizontal strip if columns >= frame_count, or
// wrapping into more rows otherwise, frames numbered left-to-right then
// top-to-bottom starting at (0,0). SpriteAnimationSystem is what actually
// advances current_frame/timer and writes the resulting SpriteFrame each
// tick; both components go on the same entity.
struct SpriteAnimation {
    glm::vec2 frame_size{16.0f, 16.0f};
    int frame_count{1};
    int columns{1};
    float frame_duration{0.1f};
    bool looping{true};

    float timer{0.0f};
    int current_frame{0};
};

struct Rect {
    glm::vec2 size{32.f, 32.f};
    renderer::Color color = renderer::Color::White;
};

struct Circle {
    float radius = 16.f;
    renderer::Color color = renderer::Color::White;
};

struct Text {
    // Which point of the text block the entity's position is: its left
    // edge (default), its horizontal center, or its right edge — always
    // its top. Lets a game center a title or right-align a counter
    // without knowing how wide the backend's font renders it.
    enum class Align { Left, Center, Right };

    std::string content;
    renderer::AssetId font{0};
    float size = 16.f;
    renderer::Color color = renderer::Color::White;
    Align align = Align::Left;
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

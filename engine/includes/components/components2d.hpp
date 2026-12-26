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
    // Drawn as big as that, smoothed. 0, 0: as many pixels as its picture.
    glm::vec2 size{0.0f, 0.0f};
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

// How its Rect looks, all lengths in pixels. Without one: sharp corners and
// a single color.
struct RectStyle {
    enum class Gradient { None, Down, Across };
    // Of its corners. Half of the size, or more: a pill, a disc.
    float radius = 0.0f;
    // From the Rect's color, at the top or on the left, to this one.
    Gradient gradient = Gradient::None;
    renderer::Color end_color = renderer::Color::Black;
    // Inside its edge.
    float border = 0.0f;
    renderer::Color border_color = renderer::Color::White;
    // Under it, fading out that far around.
    float shadow = 0.0f;
    renderer::Color shadow_color = renderer::Color(0.0f, 0.0f, 0.0f, 0.5f);
    glm::vec2 shadow_offset{0.0f, 4.0f};
};

struct Circle {
    float radius = 16.f;
    renderer::Color color = renderer::Color::White;
};

struct Text {
    // Which point of the text block the entity's position is: its left
    // edge (default), its horizontal center, or its right edge — always
    // its top. Lets a game center a title or right-align a counter
    // without knowing how wide the backend's font renders it. Each line
    // on its own.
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

// Times the alpha of all its 2D components: to fade in or out what keeps its
// colors.
struct Opacity {
    float value = 1.0f;
};

// Its 2D components are only drawn within this rectangle, in pixels from the
// top left of the screen (or of its CanvasTarget).
struct Clip {
    glm::vec2 position{0.0f, 0.0f};
    glm::vec2 size{0.0f, 0.0f};
};

// What is drawn over what on the same picture: higher ones over lower ones,
// whatever the kinds. 0 without it. Within a layer, Sprites, then Rects,
// Circles and Texts, each in the order they were made.
struct Layer {
    int order = 0;
};

// Pins this entity's 2D components (Sprite, Rect, Circle, Text) to a point
// of the 3D world: they're drawn where the entity's own position (its
// GlobalTransform, gameplay space, z = altitude) appears through the
// active 3D camera, instead of at that position read as pixels. A health
// bar over an enemy, a name tag, an objective marker: parent the entity
// to what it labels (or copy its position) and it follows on screen,
// keeping its pixel size.
//
// Hidden while the point is behind the camera, beyond max_distance, and
// (unless `occluded` is off) while something solid stands in front of it
// (renderer::SceneOccluders: the boxes, spheres and floors drawn — the
// entity itself aside). Rotation is ignored.
// Without an active 3D camera the component does nothing: the entity is
// drawn as usual. See renderer::CameraView for the projection itself.
struct WorldAnchor {
    // Gameplay units added to the entity's position before projecting
    // (not turned by its rotation): {0, 0, 30} is 30 units above it.
    glm::vec3 world_offset{ 0.0f, 0.0f, 0.0f };
    // Pixels added after projecting (y down): {0, -20} sits 20 px above.
    // Scaled along with the element (see reference_distance).
    glm::vec2 screen_offset{ 0.0f, 0.0f };
    // World units; 0 = no limit.
    float max_distance = 0.0f;
    // > 0: the element is scaled by reference_distance / its distance to
    // the camera (full size at that distance, smaller further away),
    // clamped to [min_scale, max_scale]. 0: always the same pixel size.
    float reference_distance = 0.0f;
    float min_scale = 0.25f;
    float max_scale = 2.0f;
    // Hidden behind walls and the like (see above); off: seen through them,
    // like the rest of the HUD.
    bool occluded = true;
};

// Draws this entity's 2D components into a render target (an
// assets::RenderTargetAsset) instead of on the screen, in that target's
// pixels (origin top-left). The target can then be shown anywhere a
// texture can: on an in-world screen (components3d::Material::texture,
// components3d::Billboard), or as a Sprite. On top of what a camera
// rendering into the same target sees, if there is one (a "REC" label
// over a security camera feed); otherwise over transparent black. A
// WorldAnchor on it projects through that target's camera.
struct CanvasTarget {
    renderer::AssetId target{0};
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

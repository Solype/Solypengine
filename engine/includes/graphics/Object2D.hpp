#pragma once

#include <string>
#include "RenderId.hpp"
#include "Color.hpp"

namespace components2d {

struct Sprite {
    renderer::AssetId texture;
    renderer::ObjectRenderId render_handle;
    glm::vec2 origin{0.0f, 0.0f};
    Color tint = Color::White;
    int layer = 0;
};

struct Rect {
    glm::vec2 size{32.f, 32.f};
    renderer::ObjectRenderId render_handle;
    Color color = Color::White;
    int layer = 0;
};

struct Circle {
    float radius = 16.f;
    renderer::ObjectRenderId render_handle;
    Color color = Color::White;
    int layer = 0;
};

struct Text {
    std::string content;
    renderer::AssetId font;
    renderer::ObjectRenderId render_handle;
    float size = 16.f;
    Color color = Color::White;
    int layer = 0;
};

struct Visibility {
    bool visible = true;
};

}

#pragma once

#include <string>
#include "RenderId.hpp"
#include "Color.hpp"

namespace components2d {

struct Sprite {
    renderer::AssetId texture;
    renderer::ObjectRenderId renderHandle;
    glm::vec2 origin{0.5f, 0.5f}; // pivot normalisé (0-1), 0.5 = centre
    Color tint = Color::White;
    int layer = 0;
};

struct Rect {
    glm::vec2 size{32.f, 32.f};
    renderer::ObjectRenderId renderHandle;
    Color color = Color::White;
    int layer = 0;
};

struct Circle {
    float radius = 16.f;
    renderer::ObjectRenderId renderHandle;
    Color color = Color::White;
    int layer = 0;
};

struct Text {
    std::string content;
    renderer::AssetId font;
    renderer::ObjectRenderId renderHandle;
    float size = 16.f;
    Color color = Color::White;
    int layer = 0;
};

}

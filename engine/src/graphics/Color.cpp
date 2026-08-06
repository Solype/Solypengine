#include "graphics/Color.hpp"
#include "glm/ext/scalar_uint_sized.hpp"
#include <cstring>

glm::uint32 renderer::Color::to_rgba8() const
{
    glm::uint32 color;
    unsigned char bytes[4] = {
        static_cast<unsigned char>(_value.r * 255.f),
        static_cast<unsigned char>(_value.g * 255.f),
        static_cast<unsigned char>(_value.b * 255.f),
        static_cast<unsigned char>(_value.a * 255.f)
    };
    memcpy(&color, bytes, sizeof(color));
    return color;
}

const renderer::Color renderer::Color::White       = {1, 1, 1, 1};
const renderer::Color renderer::Color::Black       = {0, 0, 0, 1};
const renderer::Color renderer::Color::Red         = {1, 0, 0, 1};
const renderer::Color renderer::Color::Green       = {0, 1, 0, 1};
const renderer::Color renderer::Color::Blue        = {0, 0, 1, 1};
const renderer::Color renderer::Color::Transparent = {0, 0, 0, 0};

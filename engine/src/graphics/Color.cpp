#include "graphics/Color.hpp"
#include "glm/ext/scalar_uint_sized.hpp"

glm::uint32 renderer::Color::to_rgba8() const
{
    glm::uint32 color;
    unsigned char bytes[4] = {
        static_cast<unsigned char>(_value.r * 255.f),
        static_cast<unsigned char>(_value.g * 255.f),
        static_cast<unsigned char>(_value.b * 255.f),
        static_cast<unsigned char>(_value.a * 255.f)
    };
    std::memcpy(&color, bytes, sizeof(color));
    return color;
}

const renderer::Color renderer::Color::White       = {255, 255, 255, 255};
const renderer::Color renderer::Color::Black       = {0,   0,   0,   255};
const renderer::Color renderer::Color::Red         = {255, 0,   0,   255};
const renderer::Color renderer::Color::Green       = {0,   255, 0,   255};
const renderer::Color renderer::Color::Blue        = {0,   0,   255, 255};
const renderer::Color renderer::Color::Transparent = {0,   0,   0,   0};

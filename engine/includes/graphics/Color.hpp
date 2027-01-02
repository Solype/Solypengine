#pragma once

#include "glm/ext/scalar_uint_sized.hpp"
#include <glm/glm.hpp>
#include <cstdint>

namespace renderer {

class Color {
public:
    // Constructeur normalisé (0.0 - 1.0), cohérent avec glm/shaders
    constexpr Color(float r, float g, float b, float a = 1.0f) : _value(r, g, b, a) {}
    explicit constexpr Color(glm::vec4 value) : _value(value) {}

    // Constructeur 0-255, plus intuitif pour du contenu/design
    static constexpr Color from_rgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        return Color(r / 255.f, g / 255.f, b / 255.f, a / 255.f);
    }

    float r() const { return _value.r; }
    float g() const { return _value.g; }
    float b() const { return _value.b; }
    float a() const { return _value.a; }

    glm::uint32 to_rgba8() const;

    const glm::vec4& value() const { return _value; }

    // Quelques couleurs courantes, pratiques pour debug/tests
    static const Color White;
    static const Color Black;
    static const Color Red;
    static const Color Green;
    static const Color Blue;
    static const Color Transparent;

private:
    glm::vec4 _value;
};

}

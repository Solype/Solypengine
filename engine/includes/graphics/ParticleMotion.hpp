#pragma once

#include "graphics/components3d.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>

// Where each particle of a components3d::Particles is: worked out from its age
// alone, so nothing is kept for any of them. In gameplay space, from the entity.
namespace renderer {

struct Particle {
    glm::vec3 at{ 0.0f };
    // Where it was Particles::stretch ago: `at` without one.
    glm::vec3 tail{ 0.0f };
    float size = 0.0f;
    // Turned by, in radians: no two puffs look the same.
    float roll = 0.0f;
    glm::vec4 color{ 1.0f };
    // How much of its life is behind it, 0 to 1.
    float part = 0.0f;
};

// From 0 to 1, always the same for the same three.
inline float particle_chance(std::uint32_t seed, std::uint32_t particle, std::uint32_t what)
{
    std::uint32_t h = seed * 0x9E3779B1u ^ (particle + 1u) * 0x85EBCA77u ^ (what + 1u) * 0xC2B2AE3Du;
    h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
    h = (h ^ (h >> 12)) * 0x297A2D39u;
    h ^= h >> 15;
    return static_cast<float>(h >> 8) / 16777216.0f;
}

// Each of a looping one starts again after so long.
inline float particles_period(components3d::Particles const& of) { return std::max({ of.over, of.life.x, of.life.y, 1e-3f }); }

// The last one is gone. Never, looping.
inline bool particles_over(components3d::Particles const& of) { return !of.looping && of.age >= of.over + std::max(of.life.x, of.life.y); }

// How far from the entity any of them may ever be, its size included.
inline float particles_reach(components3d::Particles const& of)
{
    float const life = std::max(of.life.x, of.life.y), fastest = std::max(std::abs(of.speed.x), std::abs(of.speed.y));
    float const size = std::max(of.size.x, of.size.y) * std::max(of.grows, 1.0f);
    return glm::length(of.box) + (fastest + glm::length(of.wind)) * life + 0.5f * std::abs(of.gravity) * life * life + size;
}

// Which of `frames` it shows: where in the texture, top-left then size, 0 to 1.
inline glm::vec4 particle_frame(components3d::Particles const& of, float part)
{
    int const columns = std::max(static_cast<int>(of.frames.x), 1), rows = std::max(static_cast<int>(of.frames.y), 1);
    int const frame = std::clamp(static_cast<int>(part * static_cast<float>(columns * rows)), 0, columns * rows - 1);
    glm::vec2 const size(1.0f / static_cast<float>(columns), 1.0f / static_cast<float>(rows));
    return { static_cast<float>(frame % columns) * size.x, static_cast<float>(frame / columns) * size.y, size.x, size.y };
}

// Nothing before its birth, nor after its end. `floor`: the height, from the
// entity, under which none goes (Particles::floor is in the world).
inline std::optional<Particle> particle_of(components3d::Particles const& of, std::uint32_t i, float floor = -1e9f)
{
    float age = of.age;
    std::uint32_t seed = of.seed;
    float const born = (of.looping ? particles_period(of) : of.over) * static_cast<float>(i) / static_cast<float>(std::max<int>(of.count, 1));
    age -= born;
    if (age < 0.0f)
        return std::nullopt;
    if (of.looping) {
        // Another one each time.
        float const turns = std::floor(age / particles_period(of));
        age -= turns * particles_period(of);
        seed += static_cast<std::uint32_t>(turns) * 7919u;
    }
    auto const chance = [&](std::uint32_t what) { return particle_chance(seed, i, what); };
    float const life = glm::mix(of.life.x, of.life.y, chance(0));
    if (life <= 0.0f || age >= life)
        return std::nullopt;

    // Around `direction`, evenly over the part of the sphere `spread` opens.
    glm::vec3 const ahead = glm::length(of.direction) > 1e-6f ? glm::normalize(of.direction) : glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 const side = glm::normalize(glm::cross(ahead, std::abs(ahead.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f)));
    glm::vec3 const other = glm::cross(ahead, side);
    float const along = 1.0f - 2.0f * std::clamp(of.spread, 0.0f, 1.0f) * chance(1);
    float const around = 6.2831853f * chance(2), out = std::sqrt(std::max(1.0f - along * along, 0.0f));
    glm::vec3 const velocity = (ahead * along + (side * std::cos(around) + other * std::sin(around)) * out) * glm::mix(of.speed.x, of.speed.y, chance(3));
    glm::vec3 const from = (glm::vec3(chance(4), chance(5), chance(6)) * 2.0f - 1.0f) * of.box;

    auto const place = [&](float t) {
        // Slowed down by the air, and as far as it would fall through it.
        float const drag = std::max(of.drag, 0.0f);
        float const went = drag < 1e-3f ? t : (1.0f - std::exp(-drag * t)) / drag;
        float const fell = drag < 1e-3f ? 0.5f * t * t : (t - went) / drag;
        glm::vec3 at = from + velocity * went + of.wind * t - glm::vec3(0.0f, 0.0f, of.gravity * fell);
        at.z = std::max(at.z, floor);
        return at;
    };
    float const part = age / life;
    Particle out_;
    out_.at = place(age);
    out_.tail = of.stretch > 0.0f ? place(std::max(age - of.stretch, 0.0f)) : out_.at;
    // Grows fast, then less and less.
    out_.size = glm::mix(of.size.x, of.size.y, chance(7)) * glm::mix(1.0f, of.grows, 1.0f - (1.0f - part) * (1.0f - part));
    out_.roll = 6.2831853f * chance(8) + glm::radians(of.spin) * (2.0f * chance(9) - 1.0f) * age;
    out_.part = part;
    auto const between = [](glm::vec4 a, glm::vec4 b, float t) {
        glm::vec4 color = glm::mix(a, b, t);
        // Thick for a while, then gone.
        color.a = glm::mix(a.a, b.a, t * t);
        return color;
    };
    float const middle = of.middle_at;
    if (middle <= 0.0f || middle >= 1.0f)
        out_.color = between(of.from.value(), of.to.value(), part);
    else if (part < middle)
        out_.color = glm::mix(of.from.value(), of.middle.value(), part / middle);
    else
        out_.color = between(of.middle.value(), of.to.value(), (part - middle) / (1.0f - middle));
    return out_;
}

}

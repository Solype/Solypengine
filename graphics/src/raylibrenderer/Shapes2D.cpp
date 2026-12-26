#include "graphics/raylibrenderer/Shapes2D.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <numbers>
#include <rlgl.h>

namespace renderer {

namespace {

// Four corners of so many steps each: enough for a disc as big as the screen.
constexpr int kMostSteps = 24;

// The edge of a rounded rectangle, or one at `inset` inside it (outside when
// negative), from its middle.
struct Outline {
    std::array<glm::vec2, 4 * (kMostSteps + 1)> points;
    int count = 0;

    Outline(glm::vec2 half, float radius, float inset, int steps)
    {
        float const round = std::max(radius - inset, 0.0f);
        glm::vec2 const corner = glm::max(half - inset - round, glm::vec2(0.0f));
        for (int i = 0; i < 4; ++i) {
            // From the right, going down: the top left comes third.
            glm::vec2 const side(i == 0 || i == 3 ? 1.0f : -1.0f, i < 2 ? 1.0f : -1.0f);
            for (int k = 0; k <= steps; ++k) {
                float const angle = (static_cast<float>(i) + static_cast<float>(k) / static_cast<float>(steps)) * std::numbers::pi_v<float> * 0.5f;
                points[static_cast<std::size_t>(count++)] = corner * side + round * glm::vec2(std::cos(angle), std::sin(angle));
            }
        }
    }
};

struct Pen {
    glm::vec2 center;
    float cosine;
    float sine;

    template<typename Colors>
    void corner(glm::vec2 point, Colors const& colors, float alpha) const
    {
        glm::vec4 const color = glm::clamp(colors(point), 0.0f, 1.0f);
        rlColor4ub(static_cast<unsigned char>(color.r * 255.0f), static_cast<unsigned char>(color.g * 255.0f),
            static_cast<unsigned char>(color.b * 255.0f), static_cast<unsigned char>(color.a * alpha * 255.0f + 0.5f));
        rlVertex2f(center.x + point.x * cosine - point.y * sine, center.y + point.x * sine + point.y * cosine);
    }

    static void begin()
    {
        rlSetTexture(rlGetTextureIdDefault());
        rlBegin(RL_QUADS);
        rlNormal3f(0.0f, 0.0f, 1.0f);
        rlTexCoord2f(0.5f, 0.5f);
    }
    static void end()
    {
        rlEnd();
        rlSetTexture(0);
    }

    // `colors`: from a point to its color.
    template<typename Colors>
    void fill(Outline const& edge, Colors const& colors, float alpha) const
    {
        rlCheckRenderBatchLimit(4 * edge.count);
        begin();
        for (int i = 0; i < edge.count; i += 2) {
            auto const at = [&](int k) { return edge.points[static_cast<std::size_t>((i + k) % edge.count)]; };
            corner({ 0.0f, 0.0f }, colors, alpha);
            corner(at(2), colors, alpha);
            corner(at(1), colors, alpha);
            corner(at(0), colors, alpha);
        }
        end();
    }
    template<typename Colors>
    void ring(Outline const& outer, float outer_alpha, Outline const& inner, float inner_alpha, Colors const& colors) const
    {
        rlCheckRenderBatchLimit(4 * outer.count);
        begin();
        for (int i = 0; i < outer.count; ++i) {
            auto const a = static_cast<std::size_t>(i);
            auto const b = static_cast<std::size_t>((i + 1) % outer.count);
            corner(inner.points[a], colors, inner_alpha);
            corner(inner.points[b], colors, inner_alpha);
            corner(outer.points[b], colors, outer_alpha);
            corner(outer.points[a], colors, outer_alpha);
        }
        end();
    }
};

}

void draw_styled_rect(Vector2 center, Vector2 size, float rotation, renderer::Color const& color,
    components2d::RectStyle const& style, float scale, float opacity)
{
    using Gradient = components2d::RectStyle::Gradient;
    glm::vec2 const half = glm::vec2(size.x, size.y) * 0.5f;
    if (half.x <= 0.0f || half.y <= 0.0f || opacity <= 0.0f)
        return;
    float const radius = std::clamp(style.radius * scale, 0.0f, std::min(half.x, half.y));
    float const angle = glm::radians(rotation);
    Pen pen{ { center.x, center.y }, std::cos(angle), std::sin(angle) };
    auto const steps_for = [](float round) { return std::clamp(static_cast<int>(std::sqrt(round) * 1.6f), 1, kMostSteps); };
    // Half a pixel each side of the edge, from nothing to all of it: a straight
    // edge between two pixels stays sharp, the others are smooth.
    constexpr float kSoft = 0.5f;

    if (float const reach = style.shadow * scale; reach > 0.0f && style.shadow_color.a() > 0.0f) {
        Pen under = pen;
        under.center += glm::vec2(style.shadow_offset.x, style.shadow_offset.y) * scale;
        auto const colors = [&](glm::vec2) { return style.shadow_color.value(); };
        constexpr int kRings = 6;
        float const deep = std::min(reach, std::min(half.x, half.y));
        int const steps = steps_for(radius + reach);
        // From deep under it to nothing, as a wide blur would.
        auto const alpha = [&](int k) {
            float const t = 1.0f - static_cast<float>(k) / kRings;
            return opacity * t * t * (3.0f - 2.0f * t);
        };
        auto const outline = [&](int k) { return Outline(half, std::max(radius, deep * 0.5f), deep - (deep + reach) * static_cast<float>(k) / kRings, steps); };
        Outline inner = outline(0);
        under.fill(inner, colors, alpha(0));
        for (int k = 1; k <= kRings; ++k) {
            Outline const outer = outline(k);
            under.ring(outer, alpha(k), inner, alpha(k - 1), colors);
            inner = outer;
        }
    }

    int const steps = steps_for(radius);
    Outline const outside(half, radius, -kSoft, steps);
    Outline const inside(half, radius, kSoft, steps);
    auto const colors = [&](glm::vec2 point) {
        if (style.gradient == Gradient::None)
            return color.value();
        float const along = style.gradient == Gradient::Down ? point.y / half.y : point.x / half.x;
        return glm::mix(color.value(), style.end_color.value(), std::clamp(along * 0.5f + 0.5f, 0.0f, 1.0f));
    };
    if (color.a() > 0.0f || style.gradient != Gradient::None) {
        pen.fill(inside, colors, opacity);
        pen.ring(outside, 0.0f, inside, opacity, colors);
    }

    if (float const border = std::min(style.border * scale, std::min(half.x, half.y)); border > 0.0f && style.border_color.a() > 0.0f) {
        auto const line = [&](glm::vec2) { return style.border_color.value(); };
        // Thinner than a pixel: fainter.
        float const alpha = opacity * std::min(border, 1.0f);
        Outline const full(half, radius, std::max(border - kSoft, kSoft), steps);
        Outline const end(half, radius, std::max(border, 1.0f) + kSoft, steps);
        pen.ring(outside, 0.0f, inside, alpha, line);
        pen.ring(inside, alpha, full, alpha, line);
        pen.ring(full, alpha, end, 0.0f, line);
    }
}

}

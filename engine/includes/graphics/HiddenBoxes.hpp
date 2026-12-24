#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace renderer {

// What large boxes (walls, floors) hide from a view, so that it isn't drawn: a
// small picture of how far they are, made on the CPU. For any projection: a
// camera's, or a sun's, whose shadow map needs nothing the roof hides from it.
// begin(), add() what hides, then ask hides().
//
// Never wrong about a hole larger than one of its cells. Through a smaller one,
// what is behind may be missing.
class HiddenBoxes {
public:
    // `view_projection`: OpenGL's clip space, whose near plane is z = -w.
    void begin(glm::mat4 const& view_projection, int width, int height)
    {
        _to_clip = view_projection;
        glm::mat4 const back = glm::inverse(view_projection);
        _plane_to_clip = glm::transpose(back);
        _eye = -back[2];
        _width = std::max(width, 1);
        _height = std::max(height, 1);
        _depth.assign(static_cast<std::size_t>(_width) * static_cast<std::size_t>(_height), kNothing);
    }

    // `box` places [-0.5, 0.5]^3, its axes at right angles.
    void add(glm::mat4 const& box)
    {
        Corners const corners = corners_of(box);
        if (off_screen(corners))
            return;
        for (int axis = 0; axis < 3; ++axis) {
            glm::vec3 const along(box[axis]);
            float const half = 0.5f * glm::dot(along, along);
            float const eye = glm::dot(glm::vec3(_eye) - glm::vec3(box[3]) * _eye.w, along);
            // Inside the slab, neither side of it is seen.
            if (std::abs(eye) <= half * _eye.w)
                continue;
            float const side = eye > 0.0f ? 1.0f : -1.0f;
            glm::vec4 const plane = _plane_to_clip * glm::vec4(along, -glm::dot(along, glm::vec3(box[3])) - side * half);
            if (std::abs(plane.z) < 1e-12f)
                continue;
            int const fixed = side > 0.0f ? 1 << axis : 0;
            int const u = 1 << (axis + 1) % 3;
            int const v = 1 << (axis + 2) % 3;
            fill({ corners[static_cast<std::size_t>(fixed)], corners[static_cast<std::size_t>(fixed | u)],
                     corners[static_cast<std::size_t>(fixed | u | v)], corners[static_cast<std::size_t>(fixed | v)] },
                glm::vec3(plane.x, plane.y, plane.w) / -plane.z);
        }
    }

    // Whether nothing in that box can be seen: behind the others, or off the
    // picture.
    bool hides(glm::mat4 const& box) const
    {
        Corners const corners = corners_of(box);
        if (off_screen(corners))
            return true;
        glm::vec3 low(1e30f);
        glm::vec2 high(-1e30f);
        for (glm::vec4 const& corner : corners) {
            if (corner.z <= -corner.w)
                return false;
            glm::vec3 const at = glm::vec3(corner) / corner.w;
            low = glm::min(low, at);
            high = glm::max(high, glm::vec2(at));
        }
        // A cell more all around: only their middles were looked at.
        glm::vec2 const size(_width, _height);
        glm::ivec2 const from(glm::clamp(glm::floor((glm::vec2(low) * 0.5f + 0.5f) * size) - 1.0f, glm::vec2(0.0f), size - 1.0f));
        glm::ivec2 const to(glm::clamp(glm::floor((high * 0.5f + 0.5f) * size) + 1.0f, glm::vec2(0.0f), size - 1.0f));
        float const nearest = low.z - 1e-6f;
        for (int y = from.y; y <= to.y; ++y) {
            // A whole row at a time: the compiler takes several cells at once.
            float const* const cells = _depth.data() + static_cast<std::ptrdiff_t>(y) * _width;
            int seen = 0;
            for (int x = from.x; x <= to.x; ++x)
                seen |= cells[x] >= nearest ? 1 : 0;
            if (seen != 0)
                return false;
        }
        return true;
    }

private:
    // Bit k of an index: which side along the axis k.
    using Corners = std::array<glm::vec4, 8>;
    static constexpr float kNothing = 1e30f;

    Corners corners_of(glm::mat4 const& box) const
    {
        glm::mat4 const m = _to_clip * box;
        Corners corners;
        for (int i = 0; i < 8; ++i)
            corners[static_cast<std::size_t>(i)] = m[3] + m[0] * ((i & 1) ? 0.5f : -0.5f) + m[1] * ((i & 2) ? 0.5f : -0.5f)
                + m[2] * ((i & 4) ? 0.5f : -0.5f);
        return corners;
    }

    // All of it past the same side.
    static bool off_screen(Corners const& corners)
    {
        int past = 63;
        for (glm::vec4 const& c : corners)
            past &= (c.x < -c.w ? 1 : 0) | (c.x > c.w ? 2 : 0) | (c.y < -c.w ? 4 : 0) | (c.y > c.w ? 8 : 0)
                | (c.z < -c.w ? 16 : 0) | (c.z > c.w ? 32 : 0);
        return past != 0;
    }

    // `plane`: the depth at x, y is plane.x * x + plane.y * y + plane.z.
    void fill(std::array<glm::vec4, 4> const& quad, glm::vec3 plane)
    {
        // The part past the near plane.
        std::array<glm::vec2, 8> points;
        std::size_t count = 0;
        glm::vec2 const size(_width, _height);
        auto put = [&](glm::vec4 const& p) { points[count++] = (glm::vec2(p) / p.w * 0.5f + 0.5f) * size; };
        for (std::size_t i = 0; i < 4; ++i) {
            glm::vec4 const& a = quad[i];
            glm::vec4 const& b = quad[(i + 1) % 4];
            float const da = a.z + a.w;
            float const db = b.z + b.w;
            if (da > 0.0f)
                put(a);
            if ((da > 0.0f) != (db > 0.0f))
                put(a + (b - a) * (da / (da - db)));
        }
        if (count < 3)
            return;
        // From there on in cells, and the farthest it is within each.
        glm::vec2 const slope = glm::vec2(plane) * 2.0f / size;
        float const start = plane.z - plane.x - plane.y + (slope.x + slope.y + std::abs(slope.x) + std::abs(slope.y)) * 0.5f;
        float low = points[0].y;
        float high = low;
        for (std::size_t i = 1; i < count; ++i) {
            low = std::min(low, points[i].y);
            high = std::max(high, points[i].y);
        }
        int const last = static_cast<int>(std::ceil(std::min(high, size.y) - 0.5f));
        for (int y = static_cast<int>(std::ceil(std::max(low, 0.0f) - 0.5f)); y < last; ++y) {
            float const middle = static_cast<float>(y) + 0.5f;
            float left = size.x;
            float right = 0.0f;
            for (std::size_t i = 0; i < count; ++i) {
                glm::vec2 const a = points[i];
                glm::vec2 const b = points[(i + 1) % count];
                if ((a.y <= middle) == (b.y <= middle))
                    continue;
                float const x = a.x + (b.x - a.x) * ((middle - a.y) / (b.y - a.y));
                left = std::min(left, x);
                right = std::max(right, x);
            }
            int const from = static_cast<int>(std::ceil(std::max(left, 0.0f) - 0.5f));
            int const to = static_cast<int>(std::ceil(std::min(right, size.x) - 0.5f));
            float const row = start + slope.y * static_cast<float>(y);
            float* const cells = _depth.data() + static_cast<std::ptrdiff_t>(y) * _width;
            for (int x = from; x < to; ++x)
                cells[x] = std::min(cells[x], row + slope.x * static_cast<float>(x));
        }
    }

    glm::mat4 _to_clip{ 1.0f };
    glm::mat4 _plane_to_clip{ 1.0f };
    glm::vec4 _eye{ 0.0f }; // w = 0: that way, infinitely far
    int _width = 0;
    int _height = 0;
    std::vector<float> _depth; // -1 near, 1 far; row 0 at the bottom
};

}

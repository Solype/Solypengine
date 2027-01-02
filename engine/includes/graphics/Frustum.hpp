#pragma once

#include "graphics/CameraView.hpp"
#include <glm/glm.hpp>
#include <array>
#include <cmath>

namespace renderer {

// What a CameraView can see: six planes (near, far, the four sides), in
// render space, facing in. The renderers skip what is wholly outside it.
// An inactive view sees everything.
class Frustum {
public:
    Frustum() = default;

    explicit Frustum(CameraView const& view)
    {
        _all = !view.active;
        if (_all)
            return;
        float const tan_v = std::tan(glm::radians(view.fov) * 0.5f);
        float const tan_h = tan_v * (view.height > 0.0f ? view.width / view.height : 1.0f);
        glm::vec3 const f = view.forward;
        glm::vec3 const e = view.eye;
        auto plane = [](glm::vec3 normal, glm::vec3 point) {
            normal = glm::normalize(normal);
            return Plane{ normal, glm::dot(normal, point) };
        };
        _planes[0] = plane(f, e + f * view.near_plane);
        _planes[1] = plane(-f, e + f * view.far_plane);
        _planes[2] = plane(f * tan_h - view.right, e);
        _planes[3] = plane(f * tan_h + view.right, e);
        _planes[4] = plane(f * tan_v - view.up, e);
        _planes[5] = plane(f * tan_v + view.up, e);
    }

    // Whether any of the sphere at `center` (render space) may be seen.
    bool sees_sphere(glm::vec3 center, float radius) const
    {
        if (_all)
            return true;
        for (Plane const& p : _planes)
            if (glm::dot(p.normal, center) - p.offset < -radius)
                return false;
        return true;
    }

    // The same of what is between those points.
    template<std::size_t Count>
    bool sees_between(std::array<glm::vec3, Count> const& points) const
    {
        if (_all)
            return true;
        for (Plane const& p : _planes) {
            bool out = true;
            for (glm::vec3 const& point : points)
                out = out && glm::dot(p.normal, point) < p.offset;
            if (out)
                return false;
        }
        return true;
    }

private:
    struct Plane {
        glm::vec3 normal{ 0.0f };
        float offset = 0.0f;
    };
    std::array<Plane, 6> _planes{};
    bool _all = true;
};

}

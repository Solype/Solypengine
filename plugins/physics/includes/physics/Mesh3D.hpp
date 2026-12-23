#pragma once

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <vector>

namespace physics {

// A closed surface of triangles, hollows included: a hitbox of any shape
// (Collider3D::Shape::Mesh). Shared by all that have it, never changed.
//
// Only make_mesh gives one: what frees it is then this plugin's code, as the
// world may hold it for a tick after the game that made it is unloaded.
class Mesh3D {
public:
    using Triangle = std::array<std::uint32_t, 3>;

    std::vector<glm::vec3> const& points() const { return _points; }
    std::vector<Triangle> const& triangles() const { return _triangles; }
    // Half the size of the smallest box around the origin with all of it in.
    glm::vec3 half_extents() const { return _half_extents; }

    struct Hit {
        float distance;
        glm::vec3 normal;
    };
    // In its own space, `direction` of length 1. From inside: at 0, back
    // where it came from, as the other shapes.
    std::optional<Hit> raycast(glm::vec3 origin, glm::vec3 direction) const;

private:
    Mesh3D() = default;
    friend std::shared_ptr<Mesh3D const> make_mesh(std::vector<glm::vec3>, std::vector<Triangle>);

    std::vector<glm::vec3> _points;
    std::vector<Triangle> _triangles;
    glm::vec3 _half_extents{ 0.0f };
};

// Each triangle counterclockwise seen from outside. Null if there is none, or
// if one is of a point that isn't there.
std::shared_ptr<Mesh3D const> make_mesh(std::vector<glm::vec3> points, std::vector<Mesh3D::Triangle> triangles);

}

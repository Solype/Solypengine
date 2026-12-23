#include "physics/Mesh3D.hpp"
#include <cmath>
#include <utility>

namespace physics {

std::shared_ptr<Mesh3D const> make_mesh(std::vector<glm::vec3> points, std::vector<Mesh3D::Triangle> triangles)
{
    if (triangles.empty())
        return nullptr;
    for (auto const& triangle : triangles)
        for (std::uint32_t const corner : triangle)
            if (corner >= points.size())
                return nullptr;
    std::shared_ptr<Mesh3D> mesh(new Mesh3D);
    for (glm::vec3 const& point : points)
        mesh->_half_extents = glm::max(mesh->_half_extents, glm::abs(point));
    mesh->_points = std::move(points);
    mesh->_triangles = std::move(triangles);
    return mesh;
}

// shortcut: every triangle, for each ray that enters its box; sort them in a
// tree past a few hundred.
std::optional<Mesh3D::Hit> Mesh3D::raycast(glm::vec3 origin, glm::vec3 direction) const
{
    std::optional<Hit> nearest;
    for (Triangle const& triangle : _triangles) {
        glm::vec3 const a = _points[triangle[0]];
        glm::vec3 const ab = _points[triangle[1]] - a;
        glm::vec3 const ac = _points[triangle[2]] - a;
        glm::vec3 const normal = glm::cross(ab, ac);
        float const facing = glm::dot(normal, direction);
        if (std::abs(facing) < 1e-12f)
            continue;
        float const distance = glm::dot(normal, a - origin) / facing;
        if (distance < 0.0f || (nearest && distance >= nearest->distance))
            continue;
        // How far along each side: all of it inside, edges included, or a ray
        // could slip between two triangles.
        glm::vec3 const in = origin + direction * distance - a;
        float const size = glm::dot(normal, normal);
        float const u = glm::dot(glm::cross(in, ac), normal) / size;
        float const v = glm::dot(glm::cross(ab, in), normal) / size;
        if (u < -1e-5f || v < -1e-5f || u + v > 1.0f + 1e-5f)
            continue;
        nearest = Hit{ distance, normal / std::sqrt(size) };
    }
    // Out by the first side met: it was inside.
    if (nearest && glm::dot(nearest->normal, direction) > 0.0f)
        return Hit{ 0.0f, -direction };
    return nearest;
}

}

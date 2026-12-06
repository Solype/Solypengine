#pragma once

#include "components/GlobalTransform.hpp"
#include "components/components2d.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/components3d.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <optional>
#include <vector>

namespace renderer {

// --- Render space --- (shared by the renderers: what they draw, and what
// SceneOccluders below hits, is placed the same way)

// An entity's placement in render space: the gameplay-to-render mapping
// (see swap_yz) applied to its whole GlobalTransform — position with z
// (altitude) becoming render y, rotation re-expressed in render axes,
// scale with y/z swapped.
inline glm::mat4 entity_render_matrix(ecs::GlobalTransform const& global)
{
    Vec3 const scale = global.get_scale();
    Vec3 const safe_scale = glm::max(scale, Vec3{1e-6f});
    glm::mat3 const rotation(
        glm::vec3(global.matrix[0]) / safe_scale.x,
        glm::vec3(global.matrix[1]) / safe_scale.y,
        glm::vec3(global.matrix[2]) / safe_scale.z);

    // Swaps y and z: its own inverse, so conjugating by it re-expresses a
    // gameplay rotation in render axes — a yaw around gameplay Z becomes a
    // yaw around render Y (sign flipped, since the swap flips handedness).
    glm::mat3 const swap(1.0f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 1.0f, 0.0f);
    glm::mat3 const render_rotation = swap * rotation * swap;

    Vec3 const pos = global.get_position();
    glm::mat4 entity = glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, pos.z, pos.y));
    entity *= glm::mat4(render_rotation);
    return glm::scale(entity, glm::vec3(scale.x, scale.z, scale.y));
}

// A MeshRenderer: the entity's placement, times the component's own
// model-space import fix-up.
inline glm::mat4 mesh_render_matrix(ecs::GlobalTransform const& global, components3d::MeshRenderer const& mesh)
{
    glm::mat4 fixup = glm::translate(glm::mat4(1.0f), mesh.offset);
    fixup = glm::rotate(fixup, glm::radians(mesh.rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
    fixup = glm::rotate(fixup, glm::radians(mesh.rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
    fixup = glm::rotate(fixup, glm::radians(mesh.rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
    fixup = glm::scale(fixup, glm::vec3(mesh.scale));
    return entity_render_matrix(global) * fixup;
}

// A Cuboid: a unit cube centered on its origin, scaled to size, then
// lifted by half its height so its bottom face sits on the entity's own
// position — all before the entity's placement, so the box turns around
// its base, like a standing object.
inline glm::mat4 cuboid_render_matrix(ecs::GlobalTransform const& global, components3d::Cuboid const& cuboid)
{
    glm::mat4 const m = glm::scale(entity_render_matrix(global), cuboid.size);
    return glm::translate(m, glm::vec3(0.0f, 0.5f, 0.0f));
}

// A Sphere3D's radius and center (render space): resting on the entity's
// position, lifted along its own up axis.
inline float sphere_render_radius(components3d::Sphere3D const& sphere, ecs::GlobalTransform const& global)
{
    Vec3 const scale = global.get_scale();
    return sphere.radius * (scale.x + scale.y + scale.z) / 3.0f;
}

inline glm::vec3 sphere_render_center(components3d::Sphere3D const& sphere, ecs::GlobalTransform const& global)
{
    glm::vec3 const up = glm::normalize(glm::vec3(global.matrix[2]));
    return swap_yz(global.get_position() + up * sphere_render_radius(sphere, global));
}

// --- What hides what ---

// Where a ray meets the scene, see SceneOccluders.
struct OccluderHit {
    // Along the ray, from its origin (world units with a unit direction).
    float distance = 0.0f;
    // The entity hit.
    std::size_t entity = 0;
};

// The solid things the screen camera drew last frame, simplified: boxes
// (Cuboids exactly, MeshRenderers by their model's bind-pose bounds),
// spheres, and floors (Planes). A resource, written by the render system
// every frame, for what has to know whether something is in sight:
// - the renderers hide a components2d::WorldAnchor's element when its
//   point is behind one (WorldAnchor::occluded);
// - a game checks a pick (renderer::pick_billboard) against it, so a menu
//   behind a wall can't be clicked through it.
// Billboards and Text3D aren't in it, nor what has a
// components3d::NotOccluding (bullets, effects) or is hidden.
struct SceneOccluders {
    struct Box {
        std::size_t entity;
        // Render space to the box's own, where it spans [-0.5, 0.5]^3.
        glm::mat4 to_local;
    };
    struct Ball {
        std::size_t entity;
        glm::vec3 center; // render space
        float radius;
    };
    struct Floor {
        std::size_t entity;
        float height; // render y
        // Half its size along render x and z around `center`; infinite:
        // no bounds.
        glm::vec2 center;
        glm::vec2 half_size;
        bool infinite;
    };

    std::vector<Box> boxes;
    std::vector<Ball> balls;
    std::vector<Floor> floors;

    void clear()
    {
        boxes.clear();
        balls.clear();
        floors.clear();
    }

    // The first thing the ray from `origin` along `direction` (gameplay
    // space, unit length) meets within max_distance, skipping the
    // entities in `ignore`.
    std::optional<OccluderHit> raycast(glm::vec3 origin, glm::vec3 direction, float max_distance,
        std::initializer_list<std::size_t> ignore = {}) const
    {
        glm::vec3 const o = swap_yz(origin);
        glm::vec3 const d = swap_yz(direction);
        auto skipped = [&ignore](std::size_t entity) {
            return std::find(ignore.begin(), ignore.end(), entity) != ignore.end();
        };
        OccluderHit best{ max_distance, 0 };
        bool found = false;
        auto consider = [&](float t, std::size_t entity) {
            if (t >= 0.0f && t < best.distance) {
                best = { t, entity };
                found = true;
            }
        };

        for (Box const& box : boxes) {
            if (skipped(box.entity))
                continue;
            // Slab test in the box's own space: the ray's parameter is the
            // same there (the transform is affine), only its direction's
            // length changes.
            glm::vec3 const lo = glm::vec3(box.to_local * glm::vec4(o, 1.0f));
            glm::vec3 const ld = glm::vec3(box.to_local * glm::vec4(d, 0.0f));
            float near_t = -std::numeric_limits<float>::infinity();
            float far_t = std::numeric_limits<float>::infinity();
            bool miss = false;
            for (int axis = 0; axis < 3 && !miss; ++axis) {
                if (std::abs(ld[axis]) < 1e-9f) {
                    miss = lo[axis] < -0.5f || lo[axis] > 0.5f;
                    continue;
                }
                float t0 = (-0.5f - lo[axis]) / ld[axis];
                float t1 = (0.5f - lo[axis]) / ld[axis];
                if (t0 > t1)
                    std::swap(t0, t1);
                near_t = std::max(near_t, t0);
                far_t = std::min(far_t, t1);
                miss = near_t > far_t;
            }
            if (!miss && far_t >= 0.0f)
                consider(std::max(near_t, 0.0f), box.entity);
        }
        for (Ball const& ball : balls) {
            if (skipped(ball.entity))
                continue;
            glm::vec3 const to_center = ball.center - o;
            float const along = glm::dot(to_center, d);
            float const gap2 = glm::dot(to_center, to_center) - along * along;
            float const r2 = ball.radius * ball.radius;
            if (gap2 > r2)
                continue;
            float const half_chord = std::sqrt(r2 - gap2);
            consider(along - half_chord >= 0.0f ? along - half_chord : along + half_chord, ball.entity);
        }
        for (Floor const& floor : floors) {
            if (skipped(floor.entity) || std::abs(d.y) < 1e-9f)
                continue;
            float const t = (floor.height - o.y) / d.y;
            if (t < 0.0f)
                continue;
            glm::vec3 const p = o + d * t;
            if (!floor.infinite && (std::abs(p.x - floor.center.x) > floor.half_size.x
                || std::abs(p.z - floor.center.y) > floor.half_size.y))
                continue;
            consider(t, floor.entity);
        }
        return found ? std::optional<OccluderHit>(best) : std::nullopt;
    }

    // Whether nothing stands between `from` and `to` (gameplay space),
    // `ignore` aside. A little slack at the far end: what sits right on
    // `to` (a marker resting on a crate's top, say) doesn't hide it.
    bool in_sight(glm::vec3 from, glm::vec3 to, std::initializer_list<std::size_t> ignore = {},
        float slack = 1.0f) const
    {
        glm::vec3 const delta = to - from;
        float const length = glm::length(delta);
        if (length <= slack)
            return true;
        return !raycast(from, delta / length, length - slack, ignore).has_value();
    }
};

// Fills `out` from what the render system's `sys_con` sees (it needs the
// GlobalTransform, Visibility, NotOccluding, Cuboid, Sphere3D, Plane and
// MeshRenderer components). `model_bounds(AssetId, glm::vec3& low,
// glm::vec3& high)` gives a model's bind-pose bounds in model space and
// returns whether it knows the model: renderers own the models.
template <typename Accessor, typename ModelBounds>
void collect_occluders(Accessor& sys_con, SceneOccluders& out, ModelBounds&& model_bounds)
{
    out.clear();
    auto counts = [&sys_con](ecs::entity entity) {
        auto &vis = sys_con.template get<components2d::Visibility>(entity);
        if (vis && !vis->visible)
            return false;
        return !sys_con.template get<components3d::NotOccluding>(entity);
    };

    for (auto [entity, cuboid] : sys_con.template query<components3d::Cuboid>()) {
        auto &global = sys_con.template get<ecs::GlobalTransform>(entity);
        if (!global || !counts(entity))
            continue;
        out.boxes.push_back({ static_cast<std::size_t>(entity), glm::inverse(cuboid_render_matrix(*global, cuboid)) });
    }
    for (auto [entity, sphere] : sys_con.template query<components3d::Sphere3D>()) {
        auto &global = sys_con.template get<ecs::GlobalTransform>(entity);
        if (!global || !counts(entity))
            continue;
        out.balls.push_back({ static_cast<std::size_t>(entity), sphere_render_center(sphere, *global),
            sphere_render_radius(sphere, *global) });
    }
    for (auto [entity, plane] : sys_con.template query<components3d::Plane>()) {
        auto &global = sys_con.template get<ecs::GlobalTransform>(entity);
        if (!global || !counts(entity))
            continue;
        Vec3 const pos = global->get_position();
        out.floors.push_back({ static_cast<std::size_t>(entity), pos.z, { pos.x, pos.y },
            plane.size * 0.5f, plane.infinite });
    }
    for (auto [entity, mesh] : sys_con.template query<components3d::MeshRenderer>()) {
        auto &global = sys_con.template get<ecs::GlobalTransform>(entity);
        if (!global || !counts(entity))
            continue;
        glm::vec3 low;
        glm::vec3 high;
        if (!model_bounds(mesh.model, low, high))
            continue;
        glm::vec3 const size = glm::max(high - low, glm::vec3(1e-3f));
        glm::mat4 const box = glm::scale(glm::translate(mesh_render_matrix(*global, mesh), (low + high) * 0.5f), size);
        out.boxes.push_back({ static_cast<std::size_t>(entity), glm::inverse(box) });
    }
}

}

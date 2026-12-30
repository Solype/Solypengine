#pragma once

#include "components/GlobalTransform.hpp"
#include "components/components2d.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/components3d.hpp"
#include <atomic>
#include <thread>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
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

// A CuboidChunk box: a Cuboid standing at `box.position` in the chunk
// entity's space. `chunk`: entity_render_matrix of the chunk's entity,
// computed once for all its boxes.
inline glm::mat4 chunk_box_render_matrix(glm::mat4 const& chunk, components3d::CuboidChunk::Box const& box)
{
    glm::mat4 placed = glm::translate(chunk, swap_yz(box.position));
    if (box.rotation != glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) {
        glm::mat3 const turned = glm::mat3_cast(box.rotation);
        placed *= glm::mat4(glm::mat3(swap_yz(turned[0]), swap_yz(turned[2]), swap_yz(turned[1])));
    }
    return glm::translate(glm::scale(placed, box.size), glm::vec3(0.0f, 0.5f, 0.0f));
}

// A sphere around every box of a CuboidChunk, in render space: what the
// renderers test against the view.
struct RenderSphere {
    glm::vec3 center{ 0.0f };
    float radius = 0.0f;
};

inline RenderSphere chunk_render_bounds(ecs::GlobalTransform const& global, components3d::CuboidChunk const& chunk)
{
    glm::vec3 const center(global.matrix * glm::vec4((chunk.low() + chunk.high()) * 0.5f, 1.0f));
    float const scale = std::max({ glm::length(glm::vec3(global.matrix[0])), glm::length(glm::vec3(global.matrix[1])),
        glm::length(glm::vec3(global.matrix[2])) });
    return { swap_yz(center), 0.5f * glm::length(chunk.high() - chunk.low()) * scale };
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
//
// Rays go through a grid on the ground plane (render x, z) once
// build_index() has run (after collect_occluders, the first ray runs it, so
// a frame that asks nothing doesn't pay for it): only the cells the
// ray crosses are looked at, nearest first, and the walk stops at the
// first cell past the nearest hit. Floors, and boxes or balls too big for
// the grid, are tested on every ray. Filled by hand without build_index(),
// or changed since, the lists are walked whole, as before.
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
    // An axis-aligned box around an occluder, render space.
    struct Bounds {
        glm::vec3 low;
        glm::vec3 high;
    };

    std::vector<Box> boxes;
    std::vector<Ball> balls;
    std::vector<Floor> floors;
    // boxes[i]'s bounds, when known (collect_occluders fills them);
    // build_index() computes the missing ones.
    std::vector<Bounds> box_bounds;

    // The grid's cell side, in world units, and the most cells (per axis)
    // one occluder may span before it's tested on every ray instead.
    static constexpr float kCellSize = 32.0f;
    static constexpr int kMaxCellSpan = 8;

    // Off, in the resource: this game never asks. A renderer may then leave it empty, unless one of
    // its WorldAnchors needs it. Large levels: it has all their boxes, at every frame.
    bool wanted = true;

    void clear()
    {
        boxes.clear();
        balls.clear();
        floors.clear();
        box_bounds.clear();
        _index.valid = false;
        _index_later = No;
    }

    // Has the first ray build the index.
    void index_when_asked() { _index_later = Asked; }

    // The bounds of a unit box ([-0.5, 0.5]^3) placed by `placement`.
    static Bounds unit_box_bounds(glm::mat4 const& placement)
    {
        glm::vec3 const center(placement[3]);
        glm::vec3 const extent = 0.5f * (glm::abs(glm::vec3(placement[0])) + glm::abs(glm::vec3(placement[1]))
            + glm::abs(glm::vec3(placement[2])));
        return { center - extent, center + extent };
    }

    // Sorts boxes and balls into the grid. Reuses its storage: no
    // allocation once the scene's size has settled.
    void build_index(float cell_size = kCellSize)
    {
        Index& ix = _index;
        ix.valid = false;
        if (box_bounds.size() != boxes.size()) {
            box_bounds.resize(boxes.size());
            for (std::size_t i = 0; i < boxes.size(); ++i)
                box_bounds[i] = unit_box_bounds(glm::inverse(boxes[i].to_local));
        }
        ix.cell = std::max(cell_size, 1e-3f);
        ix.inverse_cell = 1.0f / ix.cell;
        ix.ranges.clear();
        ix.large.clear();
        ix.low = glm::vec3(std::numeric_limits<float>::infinity());
        ix.high = glm::vec3(-std::numeric_limits<float>::infinity());

        std::size_t entries = 0;
        auto add = [&](std::uint32_t item, Bounds bounds) {
            // A hair larger, so a hit right on a cell's edge is in both.
            bounds.low -= glm::vec3(1e-3f);
            bounds.high += glm::vec3(1e-3f);
            bool const finite = glm::all(glm::lessThan(glm::abs(bounds.low), glm::vec3(1e30f)))
                && glm::all(glm::lessThan(glm::abs(bounds.high), glm::vec3(1e30f)));
            if (!finite) {
                ix.large.push_back(item);
                return;
            }
            CellRange range;
            range.item = item;
            range.x0 = static_cast<int>(std::floor(bounds.low.x * ix.inverse_cell));
            range.x1 = static_cast<int>(std::floor(bounds.high.x * ix.inverse_cell));
            range.z0 = static_cast<int>(std::floor(bounds.low.z * ix.inverse_cell));
            range.z1 = static_cast<int>(std::floor(bounds.high.z * ix.inverse_cell));
            if (range.x1 - range.x0 >= kMaxCellSpan || range.z1 - range.z0 >= kMaxCellSpan) {
                ix.large.push_back(item);
                return;
            }
            ix.low = glm::min(ix.low, bounds.low);
            ix.high = glm::max(ix.high, bounds.high);
            entries += static_cast<std::size_t>((range.x1 - range.x0 + 1) * (range.z1 - range.z0 + 1));
            ix.ranges.push_back(range);
        };
        for (std::size_t i = 0; i < boxes.size(); ++i)
            add(static_cast<std::uint32_t>(i), box_bounds[i]);
        for (std::size_t i = 0; i < balls.size(); ++i) {
            glm::vec3 const r(std::abs(balls[i].radius));
            add(static_cast<std::uint32_t>(i) | kBallBit, { balls[i].center - r, balls[i].center + r });
        }

        // Cells hashed into buckets, laid out flat: bucket b's items are
        // items[starts[b] .. starts[b + 1]). Two cells sharing a bucket
        // only cost a few extra exact tests.
        std::size_t buckets = 16;
        while (buckets < entries * 2)
            buckets *= 2;
        ix.mask = static_cast<std::uint32_t>(buckets - 1);
        ix.starts.assign(buckets + 1, 0);
        for (CellRange const& r : ix.ranges)
            for (int x = r.x0; x <= r.x1; ++x)
                for (int z = r.z0; z <= r.z1; ++z)
                    ++ix.starts[(cell_hash(x, z) & ix.mask) + 1];
        for (std::size_t b = 0; b < buckets; ++b)
            ix.starts[b + 1] += ix.starts[b];
        ix.items.resize(entries);
        ix.cursor.assign(ix.starts.begin(), ix.starts.end() - 1);
        for (CellRange const& r : ix.ranges)
            for (int x = r.x0; x <= r.x1; ++x)
                for (int z = r.z0; z <= r.z1; ++z)
                    ix.items[ix.cursor[cell_hash(x, z) & ix.mask]++] = r.item;

        ix.box_count = boxes.size();
        ix.ball_count = balls.size();
        ix.valid = true;
    }

    // Whether raycast goes through the grid: build_index() ran and no box
    // or ball was added or removed since.
    bool indexed() const
    {
        build_index_if_asked();
        return _index.valid && _index.box_count == boxes.size() && _index.ball_count == balls.size()
            && box_bounds.size() == boxes.size();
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
        auto test_item = [&](std::uint32_t item) {
            float t = 0.0f;
            if ((item & kBallBit) != 0) {
                Ball const& ball = balls[item & ~kBallBit];
                if (!skipped(ball.entity) && hit_ball(ball, o, d, t))
                    consider(t, ball.entity);
            } else {
                Box const& box = boxes[item];
                if (!skipped(box.entity) && hit_box(box, o, d, t))
                    consider(t, box.entity);
            }
        };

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

        if (!indexed()) {
            for (std::size_t i = 0; i < boxes.size(); ++i)
                test_item(static_cast<std::uint32_t>(i));
            for (std::size_t i = 0; i < balls.size(); ++i)
                test_item(static_cast<std::uint32_t>(i) | kBallBit);
            return found ? std::optional<OccluderHit>(best) : std::nullopt;
        }

        Index const& ix = _index;
        for (std::uint32_t const item : ix.large)
            test_item(item);
        if (!ix.ranges.empty())
            walk_grid(o, d, best.distance, [&](std::uint32_t bucket, float cell_end) {
                for (std::uint32_t i = ix.starts[bucket]; i < ix.starts[bucket + 1]; ++i)
                    test_item(ix.items[i]);
                // Whatever is hit before this cell's far side was in a
                // cell already walked: nothing further can be nearer.
                return found && best.distance <= cell_end;
            });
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

private:
    static constexpr std::uint32_t kBallBit = 0x80000000u;

    struct CellRange {
        std::uint32_t item;
        int x0, z0, x1, z1;
    };
    struct Index {
        bool valid = false;
        std::size_t box_count = 0;
        std::size_t ball_count = 0;
        float cell = kCellSize;
        float inverse_cell = 1.0f / kCellSize;
        // Around every gridded item.
        glm::vec3 low{ 0.0f };
        glm::vec3 high{ 0.0f };
        std::uint32_t mask = 0;
        std::vector<std::uint32_t> starts;
        std::vector<std::uint32_t> items;
        std::vector<std::uint32_t> large;
        std::vector<CellRange> ranges;
        std::vector<std::uint32_t> cursor;
    };
    Index _index;
    enum Later : int { No, Asked, Building };
    mutable int _index_later = No;

    // Several systems may ask at the same time: one builds, the others wait.
    // No static mutex: each Windows library would have its own.
    void build_index_if_asked() const
    {
        std::atomic_ref<int> later(_index_later);
        int state = Asked;
        if (later.load(std::memory_order_acquire) == No)
            return;
        if (later.compare_exchange_strong(state, Building)) {
            const_cast<SceneOccluders *>(this)->build_index();
            later.store(No, std::memory_order_release);
            return;
        }
        while (later.load(std::memory_order_acquire) != No)
            std::this_thread::yield();
    }

    static std::uint32_t cell_hash(int x, int z)
    {
        return (static_cast<std::uint32_t>(x) * 73856093u) ^ (static_cast<std::uint32_t>(z) * 19349663u);
    }

    // Slab test in the box's own space: the ray's parameter is the same
    // there (the transform is affine), only its direction's length changes.
    static bool hit_box(Box const& box, glm::vec3 o, glm::vec3 d, float& t)
    {
        glm::vec3 const lo = glm::vec3(box.to_local * glm::vec4(o, 1.0f));
        glm::vec3 const ld = glm::vec3(box.to_local * glm::vec4(d, 0.0f));
        float near_t = -std::numeric_limits<float>::infinity();
        float far_t = std::numeric_limits<float>::infinity();
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(ld[axis]) < 1e-9f) {
                if (lo[axis] < -0.5f || lo[axis] > 0.5f)
                    return false;
                continue;
            }
            float t0 = (-0.5f - lo[axis]) / ld[axis];
            float t1 = (0.5f - lo[axis]) / ld[axis];
            if (t0 > t1)
                std::swap(t0, t1);
            near_t = std::max(near_t, t0);
            far_t = std::min(far_t, t1);
            if (near_t > far_t)
                return false;
        }
        if (far_t < 0.0f)
            return false;
        t = std::max(near_t, 0.0f);
        return true;
    }

    static bool hit_ball(Ball const& ball, glm::vec3 o, glm::vec3 d, float& t)
    {
        glm::vec3 const to_center = ball.center - o;
        float const along = glm::dot(to_center, d);
        float const gap2 = glm::dot(to_center, to_center) - along * along;
        float const r2 = ball.radius * ball.radius;
        if (gap2 > r2)
            return false;
        float const half_chord = std::sqrt(r2 - gap2);
        t = along - half_chord >= 0.0f ? along - half_chord : along + half_chord;
        return true;
    }

    // Calls visit(bucket, t at the cell's far side) for each grid cell the
    // ray crosses within [0, max_distance], nearest first, until visit
    // returns true. Only within the gridded items' bounds.
    template <typename Visit>
    void walk_grid(glm::vec3 o, glm::vec3 d, float max_distance, Visit&& visit) const
    {
        Index const& ix = _index;
        float t0 = 0.0f;
        float t1 = max_distance;
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(d[axis]) < 1e-9f) {
                if (o[axis] < ix.low[axis] || o[axis] > ix.high[axis])
                    return;
                continue;
            }
            float a = (ix.low[axis] - o[axis]) / d[axis];
            float b = (ix.high[axis] - o[axis]) / d[axis];
            if (a > b)
                std::swap(a, b);
            t0 = std::max(t0, a);
            t1 = std::min(t1, b);
            if (t0 > t1)
                return;
        }

        int const min_x = static_cast<int>(std::floor(ix.low.x * ix.inverse_cell));
        int const max_x = static_cast<int>(std::floor(ix.high.x * ix.inverse_cell));
        int const min_z = static_cast<int>(std::floor(ix.low.z * ix.inverse_cell));
        int const max_z = static_cast<int>(std::floor(ix.high.z * ix.inverse_cell));
        glm::vec3 const start = o + d * t0;
        int x = std::clamp(static_cast<int>(std::floor(start.x * ix.inverse_cell)), min_x, max_x);
        int z = std::clamp(static_cast<int>(std::floor(start.z * ix.inverse_cell)), min_z, max_z);

        float const inf = std::numeric_limits<float>::infinity();
        int const step_x = d.x > 1e-9f ? 1 : (d.x < -1e-9f ? -1 : 0);
        int const step_z = d.z > 1e-9f ? 1 : (d.z < -1e-9f ? -1 : 0);
        float next_x = step_x == 0 ? inf : ((static_cast<float>(x + (step_x > 0 ? 1 : 0)) * ix.cell) - o.x) / d.x;
        float next_z = step_z == 0 ? inf : ((static_cast<float>(z + (step_z > 0 ? 1 : 0)) * ix.cell) - o.z) / d.z;
        float const delta_x = step_x == 0 ? inf : ix.cell / std::abs(d.x);
        float const delta_z = step_z == 0 ? inf : ix.cell / std::abs(d.z);

        // Never more cells than the bounds hold along a straight line.
        for (int guard = (max_x - min_x) + (max_z - min_z) + 2; guard >= 0; --guard) {
            float const cell_end = std::min(std::min(next_x, next_z), t1);
            if (visit(cell_hash(x, z) & ix.mask, cell_end) || cell_end >= t1)
                return;
            if (next_x < next_z) {
                x += step_x;
                next_x += delta_x;
            } else {
                z += step_z;
                next_z += delta_z;
            }
            if (x < min_x || x > max_x || z < min_z || z > max_z)
                return;
        }
    }
};

// What collect_occluders keeps from one frame to the next: a box whose
// entity hasn't moved (same GlobalTransform, same component) gets its
// inverse and bounds back from here instead of having them recomputed.
// One per renderer, kept across frames.
class OccluderCache {
public:
    // What a box is computed from.
    struct Key {
        glm::mat4 placement{ 1.0f }; // the entity's GlobalTransform matrix
        glm::vec3 a{ 0.0f };         // cuboid: size; mesh: offset
        glm::vec3 b{ 0.0f };         // mesh: rotation
        float c = 0.0f;              // mesh: scale
        std::size_t model = 0;       // mesh: model id
        bool operator==(Key const&) const = default;
    };
    struct Entry {
        bool valid = false;
        Key key;
        glm::mat4 to_local{ 1.0f };
        SceneOccluders::Bounds bounds{};
    };
    enum Kind { CuboidBox = 0, MeshBox = 1 };

    // How many boxes the last collect had to compute (the rest came from
    // here).
    std::size_t recomputed = 0;

    // The slot for `entity`'s box of `kind`; null past kMaxEntity (then
    // it's simply computed every frame).
    Entry* slot(Kind kind, std::size_t entity)
    {
        if (entity >= kMaxEntity)
            return nullptr;
        std::vector<Entry>& slots = _slots[kind];
        if (slots.size() <= entity)
            slots.resize(entity + 1);
        return &slots[entity];
    }

    // A CuboidChunk's boxes, kept while its placement and its boxes
    // (CuboidChunk::revision) stay the same.
    struct ChunkEntry {
        bool valid = false;
        glm::mat4 placement{ 1.0f };
        std::uint64_t revision = 0;
        std::vector<glm::mat4> to_local;
        std::vector<SceneOccluders::Bounds> bounds;
    };

    // The slot for chunk `entity`; null past kMaxEntity.
    ChunkEntry* chunk_slot(std::size_t entity)
    {
        if (entity >= kMaxEntity)
            return nullptr;
        if (_chunks.size() <= entity)
            _chunks.resize(entity + 1);
        return &_chunks[entity];
    }

private:
    static constexpr std::size_t kMaxEntity = std::size_t{ 1 } << 20;
    std::vector<Entry> _slots[2];
    std::vector<ChunkEntry> _chunks;
};

// Fills `out` from what the render system's `sys_con` sees (it needs the
// GlobalTransform, Visibility, NotOccluding, Cuboid, CuboidChunk,
// Sphere3D, Plane and MeshRenderer components), then indexes it (SceneOccluders::build_index).
// `model_bounds(AssetId, glm::vec3& low, glm::vec3& high)` gives a model's
// bind-pose bounds in model space and returns whether it knows the model:
// renderers own the models. With a `cache`, boxes that haven't moved since
// the last call aren't recomputed.
template <typename Accessor, typename ModelBounds>
void collect_occluders(Accessor& sys_con, SceneOccluders& out, ModelBounds&& model_bounds,
    OccluderCache* cache = nullptr)
{
    out.clear();
    if (cache != nullptr)
        cache->recomputed = 0;
    auto counts = [&sys_con](ecs::entity entity) {
        auto &vis = sys_con.template get<components2d::Visibility>(entity);
        if (vis && !vis->visible)
            return false;
        return !sys_con.template get<components3d::NotOccluding>(entity);
    };
    // `placement()`: the unit box's render matrix, if there is one.
    auto add_box = [&](OccluderCache::Kind kind, std::size_t entity, OccluderCache::Key const& key, auto&& placement) {
        OccluderCache::Entry* entry = cache != nullptr ? cache->slot(kind, entity) : nullptr;
        if (entry != nullptr && entry->valid && entry->key == key) {
            out.boxes.push_back({ entity, entry->to_local });
            out.box_bounds.push_back(entry->bounds);
            return;
        }
        std::optional<glm::mat4> const box = placement();
        if (!box)
            return;
        glm::mat4 const to_local = glm::inverse(*box);
        SceneOccluders::Bounds const bounds = SceneOccluders::unit_box_bounds(*box);
        if (cache != nullptr)
            ++cache->recomputed;
        if (entry != nullptr)
            *entry = { true, key, to_local, bounds };
        out.boxes.push_back({ entity, to_local });
        out.box_bounds.push_back(bounds);
    };

    for (auto [entity, cuboid] : sys_con.template query<components3d::Cuboid>()) {
        auto &global = sys_con.template get<ecs::GlobalTransform>(entity);
        if (!global || !counts(entity))
            continue;
        OccluderCache::Key key;
        key.placement = global->matrix;
        key.a = cuboid.size;
        add_box(OccluderCache::CuboidBox, static_cast<std::size_t>(entity), key,
            [&]() -> std::optional<glm::mat4> { return cuboid_render_matrix(*global, cuboid); });
    }
    for (auto [entity, chunk] : sys_con.template query<components3d::CuboidChunk>()) {
        auto &global = sys_con.template get<ecs::GlobalTransform>(entity);
        if (!global || !counts(entity))
            continue;
        std::size_t const id = static_cast<std::size_t>(entity);
        OccluderCache::ChunkEntry uncached;
        OccluderCache::ChunkEntry* entry = cache != nullptr ? cache->chunk_slot(id) : nullptr;
        if (entry == nullptr)
            entry = &uncached;
        if (!entry->valid || entry->placement != global->matrix || entry->revision != chunk.revision()) {
            entry->to_local.clear();
            entry->bounds.clear();
            glm::mat4 const placement = entity_render_matrix(*global);
            for (components3d::CuboidChunk::Box const& box : chunk.boxes()) {
                glm::mat4 const placed = chunk_box_render_matrix(placement, box);
                entry->to_local.push_back(glm::inverse(placed));
                entry->bounds.push_back(SceneOccluders::unit_box_bounds(placed));
            }
            entry->valid = true;
            entry->placement = global->matrix;
            entry->revision = chunk.revision();
            if (cache != nullptr)
                cache->recomputed += chunk.boxes().size();
        }
        for (std::size_t i = 0; i < entry->to_local.size(); ++i) {
            out.boxes.push_back({ id, entry->to_local[i] });
            out.box_bounds.push_back(entry->bounds[i]);
        }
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
        OccluderCache::Key key;
        key.placement = global->matrix;
        key.a = mesh.offset;
        key.b = mesh.rotation;
        key.c = mesh.scale;
        key.model = mesh.model.value();
        add_box(OccluderCache::MeshBox, static_cast<std::size_t>(entity), key, [&]() -> std::optional<glm::mat4> {
            glm::vec3 low;
            glm::vec3 high;
            if (!model_bounds(mesh.model, low, high))
                return std::nullopt;
            glm::vec3 const size = glm::max(high - low, glm::vec3(1e-3f));
            return glm::scale(glm::translate(mesh_render_matrix(*global, mesh), (low + high) * 0.5f), size);
        });
    }
    out.index_when_asked();
}

}

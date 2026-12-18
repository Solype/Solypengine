#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>

#include "Transform.hpp"
#include "ecs/Entity.hpp"
#include "ecs/SparseArray.hpp"

namespace ecs {

struct GlobalTransform {
    std::optional<ecs::entity> _parent;
    Mat4 matrix;

    // Render interpolation, kept by Core and TransformSystem (see the
    // functions below); game code reads and writes `matrix` only.
    // `matrix` at the start of the tick, and whether it was a placement
    // TransformSystem had computed by then.
    Mat4 previous{ 1.0f };
    bool previous_valid = false;
    // TransformSystem has computed `matrix` at least once.
    bool placed = false;
    // While Graphics runs, `matrix` holds the drawn placement and this one
    // the tick's, put back right after.
    Mat4 tick_matrix{ 1.0f };
    bool interpolated = false;

    Vec3 get_position() const;
    Vec3 get_scale() const;
    Vec3 get_rotation() const;
    Quat get_rotation_quat() const;
};

// Between two placements: position and scale lerped, rotation slerped.
// `to` as is when one of them can't be split that way (a zero scale, a
// mirror).
Mat4 interpolate_placement(Mat4 const& from, Mat4 const& to, float t);

// Core, before each tick: every placement as the tick starts.
void capture_previous_placements(sparse_array<GlobalTransform>& globals);
// Core, around Graphics: what is drawn is `alpha` (EngineState::tick_alpha)
// of the way from the previous tick's placement to the last tick's, so
// motion is smooth at any frame rate, one tick behind the simulation;
// then the tick's placements are put back.
// shortcut: a teleport is drawn crossing the gap for one frame; add a
// way to skip the blend (a flag on Transform) when that shows.
void apply_interpolated_placements(sparse_array<GlobalTransform>& globals, float alpha);
void restore_tick_placements(sparse_array<GlobalTransform>& globals);

}

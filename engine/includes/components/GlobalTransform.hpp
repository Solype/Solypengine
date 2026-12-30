#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>

#include "Transform.hpp"
#include "ecs/Entity.hpp"
#include "ecs/SparseArray.hpp"
#include <functional>
#include <vector>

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
// Which ones the functions below have to look at, so that only the first goes
// through all of them: those drawn elsewhere than where the tick left them, and
// those attached to another. The same one given to the three; without, they look at all.
struct DrawnPlacements {
    std::vector<std::size_t> moved;
    std::vector<std::size_t> attached;
};

// Core, around Graphics: what is drawn is `alpha` (EngineState::tick_alpha)
// of the way from the previous tick's placement to the last tick's, so
// motion is smooth at any frame rate, one tick behind the simulation;
// then the tick's placements are put back. Transform::teleport skips the
// blend.
void apply_interpolated_placements(sparse_array<GlobalTransform>& globals, float alpha, DrawnPlacements* drawn = nullptr);
void restore_tick_placements(sparse_array<GlobalTransform>& globals, DrawnPlacements const* drawn = nullptr);

// The rotation, in the world, its entity is drawn with, whatever the last
// tick's: a player's view follows the mouse at every frame, not at every
// tick. What is attached to it (a camera, a weapon) turns with it. Set every
// frame by an Update system, to what the simulation is about to turn it to.
// Not on an entity attached to another that has one.
struct DrawnRotation {
    Quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    // Off: drawn as the ticks say.
    bool enabled = true;
};

// Core, right after apply_interpolated_placements. Put back the same way.
// `is_valid`: registry::is_entity_valid, for the parents.
void apply_drawn_rotations(sparse_array<GlobalTransform>& globals, sparse_array<DrawnRotation> const& rotations,
    std::function<bool(ecs::entity const&)> const& is_valid, DrawnPlacements* drawn = nullptr);

}

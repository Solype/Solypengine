
#include "components/GlobalTransform.hpp"
#include "glm/gtc/quaternion.hpp"
#include "glm/trigonometric.hpp"
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>

Vec3 ecs::GlobalTransform::get_position() const
{
    return {
        this->matrix[3][0],
        this->matrix[3][1],
        this->matrix[3][2]
    };
}

Vec3 ecs::GlobalTransform::get_scale() const
{
    return {
        glm::length(Vec3(this->matrix[0])),
        glm::length(Vec3(this->matrix[1])),
        glm::length(Vec3(this->matrix[2]))
    };
}

Quat ecs::GlobalTransform::get_rotation_quat() const
{
    Vec3 scale = this->get_scale();

    glm::mat3 rot;
    rot[0] = glm::vec3(this->matrix[0]) / scale.x;
    rot[1] = glm::vec3(this->matrix[1]) / scale.y;
    rot[2] = glm::vec3(this->matrix[2]) / scale.z;

    return glm::quat_cast(rot);
}

Vec3 ecs::GlobalTransform::get_rotation() const
{
    return glm::degrees(glm::eulerAngles(this->get_rotation_quat()));
}

Mat4 ecs::interpolate_placement(Mat4 const& from, Mat4 const& to, float t)
{
    auto split = [](Mat4 const& m, Vec3& position, Vec3& scale, Quat& rotation) {
        scale = { glm::length(Vec3(m[0])), glm::length(Vec3(m[1])), glm::length(Vec3(m[2])) };
        if (scale.x < 1e-6f || scale.y < 1e-6f || scale.z < 1e-6f || glm::determinant(glm::mat3(m)) <= 0.0f)
            return false;
        position = Vec3(m[3]);
        rotation = glm::quat_cast(glm::mat3(Vec3(m[0]) / scale.x, Vec3(m[1]) / scale.y, Vec3(m[2]) / scale.z));
        return true;
    };
    Vec3 from_position, from_scale, to_position, to_scale;
    Quat from_rotation, to_rotation;
    if (!split(from, from_position, from_scale, from_rotation) || !split(to, to_position, to_scale, to_rotation))
        return to;

    Mat4 out = glm::mat4_cast(glm::slerp(from_rotation, to_rotation, t));
    Vec3 const scale = glm::mix(from_scale, to_scale, t);
    out[0] *= scale.x;
    out[1] *= scale.y;
    out[2] *= scale.z;
    out[3] = glm::vec4(glm::mix(from_position, to_position, t), 1.0f);
    return out;
}

void ecs::capture_previous_placements(sparse_array<GlobalTransform>& globals)
{
    for (std::size_t const index : globals.used_indices()) {
        auto& global = globals[index];
        if (!global)
            continue;
        global->previous = global->matrix;
        global->previous_valid = global->placed;
    }
}

void ecs::apply_interpolated_placements(sparse_array<GlobalTransform>& globals, float alpha, DrawnPlacements* drawn)
{
    if (drawn != nullptr)
        drawn->moved.clear(), drawn->attached.clear();
    alpha = glm::clamp(alpha, 0.0f, 1.0f);
    for (std::size_t const index : globals.used_indices()) {
        auto& global = globals[index];
        if (drawn != nullptr && global && global->_parent)
            drawn->attached.push_back(index);
        if (!global || !global->previous_valid || global->previous == global->matrix)
            continue;
        global->tick_matrix = global->matrix;
        global->matrix = interpolate_placement(global->previous, global->matrix, alpha);
        global->interpolated = true;
        if (drawn != nullptr)
            drawn->moved.push_back(index);
    }
}

void ecs::restore_tick_placements(sparse_array<GlobalTransform>& globals, DrawnPlacements const* drawn)
{
    for (std::size_t const index : drawn != nullptr ? drawn->moved : globals.used_indices()) {
        auto& global = globals[index];
        if (!global || !global->interpolated)
            continue;
        global->matrix = global->tick_matrix;
        global->interpolated = false;
    }
}

void ecs::apply_drawn_rotations(sparse_array<GlobalTransform>& globals, sparse_array<DrawnRotation> const& rotations,
    std::function<bool(ecs::entity const&)> const& is_valid, DrawnPlacements* drawn)
{
    auto const turns = [&](std::size_t index) {
        return rotations.contains(index) && rotations[index]->enabled && globals.contains(index);
    };
    if (std::ranges::none_of(rotations.used_indices(), turns))
        return;

    // Found before anything turns: the owners' own rotations are still there.
    std::vector<std::pair<std::size_t, Mat4>> turned;
    std::vector<std::size_t> some;
    if (drawn != nullptr) {
        some = drawn->attached;
        for (std::size_t const index : rotations.used_indices())
            if (turns(index) && !globals[index]->_parent)
                some.push_back(index);
    }
    for (std::size_t const index : drawn != nullptr ? some : globals.used_indices()) {
        if (!globals.contains(index))
            continue;
        // Itself, or the first above it. Parents may go in circles.
        std::size_t owner = index;
        for (std::size_t steps = 0; !turns(owner) && steps < globals.used_indices().size(); ++steps) {
            auto const& parent = globals[owner]->_parent;
            if (!parent || !is_valid(*parent) || !globals.contains(*parent))
                break;
            owner = *parent;
        }
        if (!turns(owner))
            continue;
        GlobalTransform const& pivot = *globals[owner];
        if (glm::any(glm::lessThan(pivot.get_scale(), Vec3(1e-6f))))
            continue;
        Mat4 const turn = glm::translate(Mat4(1.0f), pivot.get_position())
            * glm::mat4_cast(rotations[owner]->rotation * glm::inverse(pivot.get_rotation_quat()))
            * glm::translate(Mat4(1.0f), -pivot.get_position());
        turned.emplace_back(index, turn * globals[index]->matrix);
    }
    for (auto const& [index, matrix] : turned) {
        GlobalTransform& global = *globals[index];
        if (!global.interpolated) {
            global.tick_matrix = global.matrix;
            if (drawn != nullptr)
                drawn->moved.push_back(index);
        }
        global.interpolated = true;
        global.matrix = matrix;
    }
}

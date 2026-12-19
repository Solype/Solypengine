#pragma once

#include <cstdint>
#include <glm/ext/vector_float3.hpp>
#include <glm/fwd.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

using Vec3 = glm::vec3;
using Quat = glm::quat;
using Mat4 = glm::mat4;

namespace ecs {

class Transform {
public:
    Vec3 get_local_position() const;
    void set_local_position(const Vec3& position);

    // Somewhere else at once (a respawn): drawn there, with what is
    // attached to it, instead of crossing what is in between (see
    // apply_interpolated_placements).
    void teleport(const Vec3& position);
    bool has_teleported() const;
    // To send it: another count than the one known is a teleport.
    std::uint8_t teleports() const;
    void set_teleports(std::uint8_t count);

    Quat get_local_rotation() const;
    void set_local_rotation(const Quat& rotation);

    Vec3 get_local_scale() const;
    void set_local_scale(const Vec3& scale);

    Mat4 get_local_matrix() const;

    bool operator==(Transform const &other) const;

    bool is_dirty() const;
    void reset_dirty();
    // What it is relative to moved: to be placed again.
    void mark_dirty();

private:
    Vec3 _local_position{0.0f, 0.0f, 0.0f};
    Quat _local_rotation{1.0f, 0.0f, 0.0f, 0.0f};
    Vec3 _local_scale{1.0f, 1.0f, 1.0f};

    bool _is_dirty = true;
    // How many times it did, and as of the last time it was placed.
    std::uint8_t _teleports = 0;
    std::uint8_t _teleports_placed = 0;
};

}

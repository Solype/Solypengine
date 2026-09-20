#pragma once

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

    Quat get_local_rotation() const;
    void set_local_rotation(const Quat& rotation);

    Vec3 get_local_scale() const;
    void set_local_scale(const Vec3& scale);

    Mat4 get_local_matrix() const;

    bool operator==(Transform const &other) const;

    bool is_dirty() const;
    void reset_dirty();

private:
    Vec3 _local_position{0.0f, 0.0f, 0.0f};
    Quat _local_rotation{1.0f, 0.0f, 0.0f, 0.0f};
    Vec3 _local_scale{1.0f, 1.0f, 1.0f};

    bool _is_dirty = true;
};

}

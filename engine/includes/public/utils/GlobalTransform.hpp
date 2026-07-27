#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include "Transform.hpp"

class GlobalTransform {
public:
    // --- Local (relatif au parent) ---
    const Transform& get_local_transform() const { return _local; }
    void set_local_transform(const Transform& local) { _local = local; }

    void set_local_position(const glm::vec3& pos) { _local.set_local_position(pos); }
    void set_local_rotation(const glm::quat& rot) { _local.set_local_rotation(rot); }
    void set_local_scale(const glm::vec3& scale) { _local.set_local_scale(scale); }

    // --- Global (monde) ---
    glm::vec3 get_global_position() const;
    glm::quat get_global_rotation() const;
    glm::vec3 get_global_scale() const;
    const glm::mat4& get_global_matrix() const { return _worldMatrix; }

    void set_global_transform(const glm::vec3& position,
                              const glm::quat& rotation,
                              const glm::vec3& scale,
                              const glm::mat4* parentWorldMatrix);

    void set_global_position(const glm::vec3& position, const glm::mat4* parentWorldMatrix);

    // --- Uniquement appelé par HierarchySystem ---
    void set_computed_world_matrix(const glm::mat4& worldMatrix) { _worldMatrix = worldMatrix; }

private:
    void decompose_and_set_local(const glm::mat4& m);

private:
    Transform _local;
    glm::mat4 _worldMatrix{1.0f};
};

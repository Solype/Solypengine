#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>

class EngineTransform
{
public:
    EngineTransform() = default;
    ~EngineTransform() = default;

    // Hierarchy
    EngineTransform* get_parent() const;
    const std::vector<EngineTransform*>& get_children() const;

    void attach_to(EngineTransform* parent);
    void detach();

    // Local transform
    glm::vec3 get_local_position() const;
    void set_local_position(const glm::vec3& position);

    glm::quat get_local_rotation() const;
    void set_local_rotation(const glm::quat& rotation);

    glm::vec3 get_local_scale() const;
    void set_local_scale(const glm::vec3& scale);

    // World transform
    glm::vec3 get_world_position() const;
    glm::quat get_world_rotation() const;
    glm::vec3 get_world_scale() const;

    glm::mat4 get_local_matrix() const;
    glm::mat4 get_world_matrix() const;

private:
    void mark_dirty();
    glm::mat4 build_local_matrix() const;

private:
    // Local transform
    glm::vec3 localPosition{0.0f, 0.0f, 0.0f};
    glm::quat localRotation{1.0f, 0.0f, 0.0f, 0.0f}; // glm::quat(w, x, y, z)
    glm::vec3 localScale{1.0f, 1.0f, 1.0f};

    // Cached matrices
    mutable bool localDirty = true;
    mutable bool worldDirty = true;

    mutable glm::mat4 localMatrix{1.0f};
    mutable glm::mat4 worldMatrix{1.0f};

    // Hierarchy
    EngineTransform* parent = nullptr;
    std::vector<EngineTransform*> children;
};

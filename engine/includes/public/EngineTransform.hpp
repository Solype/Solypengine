#pragma once

#include <raylib.h>
#include <raymath.h>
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
    Vector3 get_local_position() const;
    void set_local_position(const Vector3& position);

    Quaternion get_local_rotation() const;
    void set_local_rotation(const Quaternion& rotation);

    Vector3 get_local_scale() const;
    void set_local_scale(const Vector3& scale);

    // World transform
    Vector3 get_world_position() const;
    Quaternion get_world_rotation() const;
    Vector3 get_world_scale() const;

    Matrix get_local_matrix() const;
    Matrix get_world_matrix() const;

private:
    void mark_dirty();
    Matrix build_local_matrix() const;

private:
    // Local transform
    Vector3 localPosition{0.0f, 0.0f, 0.0f};
    Quaternion localRotation{0.0f, 0.0f, 0.0f, 1.0f};
    Vector3 localScale{1.0f, 1.0f, 1.0f};

    // Cached matrices
    mutable bool localDirty = true;
    mutable bool worldDirty = true;

    mutable Matrix localMatrix = MatrixIdentity();
    mutable Matrix worldMatrix = MatrixIdentity();

    // Hierarchy
    EngineTransform* parent = nullptr;
    std::vector<EngineTransform*> children;
};
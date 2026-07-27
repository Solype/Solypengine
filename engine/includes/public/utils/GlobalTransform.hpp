#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include "Transform.hpp"

class GlobalTransform {
public:
    // --- Local (relatif au parent) ---
    const Transform& get_local_transform() const { return _local; }
    void set_local_transform(const Transform& local) { _local = local; }

    void set_local_position(const Vec3& pos) { _local.set_local_position(pos); }
    void set_local_rotation(const Quat& rot) { _local.set_local_rotation(rot); }
    void set_local_scale(const Vec3& scale) { _local.set_local_scale(scale); }

    // --- Global (monde) ---
    Vec3 get_global_position() const;
    Quat get_global_rotation() const;
    Vec3 get_global_scale() const;
    const Mat4& get_global_matrix() const;

    void set_global_transform(const Vec3& position, const Quat& rotation, const Vec3& scale, const Mat4* parentWorldMatrix);

    void set_global_position(const Vec3& position, const Mat4* parentWorldMatrix);

    // --- Called by HierarchySystem ---
    void set_computed_world_matrix(const Mat4& worldMatrix);

private:
    void decompose_and_set_local(const Mat4& m);

private:
    Transform _local;
    Mat4 _worldMatrix{1.0f};
};

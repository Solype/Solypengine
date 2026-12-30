#include "animation/Pose.hpp"
#include "graphics/SceneOccluders.hpp"
#include <algorithm>
#include <utility>

namespace anim {

namespace {

// Swaps y and z: from the game's axes to the renderers', and back.
glm::mat4 const kSwap(1.0f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f, 0.0f,  0.0f, 1.0f, 0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 1.0f);

// The MeshRenderer's own offset, rotation and scale.
glm::mat4 import_fixup(components3d::MeshRenderer const& mesh)
{
    ecs::GlobalTransform origin;
    origin.matrix = Mat4(1.0f);
    return renderer::mesh_render_matrix(origin, mesh);
}

glm::quat rotation_of(glm::mat4 const& m)
{
    glm::mat3 axes(m);
    for (int i = 0; i < 3; ++i) {
        float const length = glm::length(axes[i]);
        if (length < 1e-12f)
            return { 1.0f, 0.0f, 0.0f, 0.0f };
        axes[i] /= length;
    }
    if (glm::determinant(axes) < 0.0f)
        axes[0] = -axes[0];
    return glm::normalize(glm::quat_cast(axes));
}

void turn_bone(Model const& model, LocalPose& pose, int bone, glm::quat const& turn)
{
    // The bone's parent's rotation in the model: turned in the model's axes,
    // said in its parent's.
    glm::quat parent(1.0f, 0.0f, 0.0f, 0.0f);
    for (int up = model.bones[static_cast<std::size_t>(bone)].parent; up >= 0; up = model.bones[static_cast<std::size_t>(up)].parent)
        parent = pose[static_cast<std::size_t>(up)].rotation * parent;
    glm::quat& rotation = pose[static_cast<std::size_t>(bone)].rotation;
    rotation = glm::normalize(glm::inverse(parent) * turn * parent * rotation);
}

}

Mat4 bone_socket(std::vector<glm::mat4> const& bones, components3d::MeshRenderer const& mesh, int bone)
{
    return bone_socket(socket_base(mesh), bones[static_cast<std::size_t>(bone)]);
}

Mat4 socket_base(components3d::MeshRenderer const& mesh)
{
    return kSwap * import_fixup(mesh);
}

Mat4 bone_socket(Mat4 const& base, glm::mat4 const& bone)
{
    // The swap on this side: two columns exchanged.
    glm::mat4 placed = base * bone;
    std::swap(placed[1], placed[2]);
    glm::mat4 socket = glm::mat4_cast(rotation_of(placed));
    socket[3] = glm::vec4(glm::vec3(placed[3]), 1.0f);
    return socket;
}

std::optional<Mat4> bone_placement(components3d::Pose const& pose, components3d::MeshRenderer const& mesh,
    ecs::GlobalTransform const& global, std::string_view bone)
{
    int const index = pose.model ? pose.model->find_bone(bone) : -1;
    if (index < 0 || pose.bones.empty())
        return std::nullopt;
    return global.matrix * bone_socket(pose.bones, mesh, index);
}

void evaluate(components3d::Pose& pose, components3d::MeshRenderer const& mesh,
    components3d::SkeletalAnimation const *animation, components3d::AnimationLayers const *layers,
    components3d::BoneRotations const *rotations, float dt)
{
    Model const& model = *pose.model;
    dt += std::exchange(pose.held_for, 0.0f);
    pose.held = false;
    // Just added, or another model: nothing to fade nor to move from.
    bool const fresh = pose.local.size() != model.bones.size();

    int const clip = animation ? animation->clip : -1;
    float const fade = animation ? animation->fade : 0.0f;
    if (fresh || fade <= 0.0f) {
        pose.fading.clear();
    } else if (clip != pose.clip) {
        pose.fading = pose.base;
        pose.fade_time = 0.0f;
    }
    pose.clip = clip;
    sample_clip(model, clip, animation ? animation->time : 0.0f, animation && animation->looping, pose.base);
    if (!pose.fading.empty()) {
        pose.fade_time += dt;
        if (pose.fade_time < fade) {
            // Slow at both ends.
            float const t = pose.fade_time / fade;
            blend_pose(pose.base, pose.fading, 1.0f - t * t * (3.0f - 2.0f * t));
        } else {
            pose.fading.clear();
        }
    }

    std::swap(pose.previous, pose.local);
    pose.local = pose.base;
    if (layers) {
        LocalPose over;
        for (auto const& layer : layers->layers) {
            if (layer.weight <= 0.0f || layer.clip < 0 || static_cast<std::size_t>(layer.clip) >= model.clips.size())
                continue;
            std::vector<bool> only;
            if (!layer.from_bone.empty())
                only = bones_under(model, model.find_bone(layer.from_bone));
            sample_clip(model, layer.clip, layer.time, layer.looping, over);
            blend_pose(pose.local, over, layer.weight, only);
        }
    }
    if (rotations && !rotations->turns.empty()) {
        glm::quat const fixup = rotation_of(import_fixup(mesh));
        for (auto const& turn : rotations->turns) {
            int const bone = model.find_bone(turn.bone);
            if (bone < 0)
                continue;
            // The same turn seen in a mirror (y and z swapped), then through
            // the import rotation.
            glm::quat const in_render(turn.rotation.w, -turn.rotation.x, -turn.rotation.z, -turn.rotation.y);
            turn_bone(model, pose.local, bone, glm::inverse(fixup) * in_render * fixup);
        }
    }
    if (fresh)
        pose.previous = pose.local;
    place_bones(model, pose.local, pose.bones);
}

void hold(components3d::Pose& pose, float dt)
{
    pose.held_for += dt;
    if (std::exchange(pose.held, true))
        return;
    pose.previous = pose.local;
    pose.drawn_held = false;
}

void draw_poses(sparse_array<components3d::Pose>& poses, float alpha)
{
    LocalPose between;
    for (std::size_t const index : poses.used_indices()) {
        auto& pose = poses[index];
        if (!pose || !pose->model || pose->local.empty())
            continue;
        // Already there.
        if (pose->held && pose->drawn_held)
            continue;
        pose->drawn_held = pose->held;
        ++pose->revision;
        between = pose->previous;
        blend_pose(between, pose->local, alpha);
        place_bones(*pose->model, between, pose->drawn);
    }
}

}

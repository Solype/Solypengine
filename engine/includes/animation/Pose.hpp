#pragma once

#include "animation/Model.hpp"
#include "components/GlobalTransform.hpp"
#include "ecs/SparseArray.hpp"
#include "graphics/components3d.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Skeletons the simulation knows: next to a MeshRenderer, Pose makes the
// engine work out where each bone is, at every tick, on a dedicated server
// too. What it adds over SkeletalAnimation alone, which renderers play by
// themselves: layers, turned bones, fades, things held in a hand, hitboxes.
// It also costs more: crowds are better without.
namespace components3d {

// Filled by PoseSystem.
struct Pose {
    // Null until the MeshRenderer's model is read.
    std::shared_ptr<anim::Model const> model;
    // Where each bone is in the model at the last tick; see
    // anim::bone_placement for where that is in the world.
    std::vector<glm::mat4> bones;
    // The same as drawn, between the last two ticks: for the renderers.
    std::vector<glm::mat4> drawn;

    // PoseSystem's own.
    anim::LocalPose local;
    anim::LocalPose previous;
    // SkeletalAnimation's part, before the layers, and what it fades from.
    anim::LocalPose base;
    anim::LocalPose fading;
    float fade_time = 0.0f;
    int clip = -1;
    // Held between two of the ticks it is worked out at (AnimationLayers::every): for how long.
    bool held = false;
    bool drawn_held = false; // `drawn` is there too
    float held_for = 0.0f;
    // Another number each time `drawn` changes.
    std::uint32_t revision = 0;
};

// Other animations played over the SkeletalAnimation, in this order: the
// legs run, the arms reload.
struct AnimationLayers {
    struct Layer {
        int clip = 0;
        // The bone it starts from, with all that's attached to it (a spine
        // for the upper body); empty for the whole body.
        std::string from_bone;
        // 0: not seen, 1: hides what is under. Fading is moving this.
        float weight = 1.0f;
        float time = 0.0f;
        float speed = 1.0f;
        bool looping = true;
        bool playing = true;
    };
    std::vector<Layer> layers;
    // The pose is worked out once in that many ticks, and holds in between, with all that is attached to
    // it: for a body nobody looks at.
    int every = 1;
};

// Bones turned once animated, with what is attached to them: a back bent to
// aim up, a head looking at something. In this order, each around its own
// place, in the entity's axes (its Transform's: -y forward, z up).
struct BoneRotations {
    struct Turn {
        std::string bone;
        Quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    };
    std::vector<Turn> turns;
};

// Follows a bone of its parent (GlobalTransform::_parent, which has a Pose):
// a weapon in a hand, a hat. Its Transform is then relative to the bone,
// whose axes are the model's with y and z swapped, as for the rest of a
// model: from Blender, z goes along the bone.
struct AttachToBone {
    std::string bone;
    // The bone in the parent's space, filled by PoseSystem.
    Mat4 socket{ 1.0f };
    // PoseSystem's: the last bone found, looked at first.
    int found = -1;
};

}

namespace anim {

// Bone `bone` (Model::find_bone) in the space of the entity showing the
// model: its place and its rotation, without any scale. `bones`: Pose's.
Mat4 bone_socket(std::vector<glm::mat4> const& bones, components3d::MeshRenderer const& mesh, int bone);
// The same in two steps, for several bones: the first depends on the mesh only.
Mat4 socket_base(components3d::MeshRenderer const& mesh);
Mat4 bone_socket(Mat4 const& base, glm::mat4 const& bone);
// In the world, at the last tick: a hitbox, the end of a barrel. Nothing if
// the model isn't read or has no such bone.
std::optional<Mat4> bone_placement(components3d::Pose const& pose, components3d::MeshRenderer const& mesh,
    ecs::GlobalTransform const& global, std::string_view bone);

// Nothing new at this tick: it stays as it is.
void hold(components3d::Pose& pose, float dt);

// The pose's tick: the clip, its fade, the layers, the turned bones.
// Any of the three may be missing.
void evaluate(components3d::Pose& pose, components3d::MeshRenderer const& mesh,
    components3d::SkeletalAnimation const *animation, components3d::AnimationLayers const *layers,
    components3d::BoneRotations const *rotations, float dt);

// Core, before Graphics: Pose::drawn, `alpha` (EngineState::tick_alpha) of
// the way between the last two ticks.
void draw_poses(sparse_array<components3d::Pose>& poses, float alpha);

}

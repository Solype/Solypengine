#include "systems/PoseSystem.hpp"
#include "ecs/Command.hpp"
#include <cstdio>
#include <optional>

void PoseSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    auto store = sys_con.resource<assets::AssetStore>();
    auto models = sys_con.resource<anim::Models>();
    if (!store.is_valid() || !models.is_valid())
        return;

    for (auto [entity, pose, mesh] : sys_con.query<components3d::Pose, components3d::MeshRenderer>()) {
        auto model = models->find(mesh.model, *store.operator->().operator->());
        if (model != pose.model) {
            pose = {};
            pose.model = std::move(model);
        }
        if (!pose.model)
            continue;
        if (auto const& layers = sys_con.get<components3d::AnimationLayers>(entity))
            for (auto const& layer : layers->layers)
                if (!layer.from_bone.empty() && pose.model->find_bone(layer.from_bone) < 0)
                    warn_missing(*pose.model, layer.from_bone);
        if (auto const& rotations = sys_con.get<components3d::BoneRotations>(entity))
            for (auto const& turn : rotations->turns)
                if (pose.model->find_bone(turn.bone) < 0)
                    warn_missing(*pose.model, turn.bone);
    }

    ++_tick;
    auto const& animations = sys_con.components<components3d::SkeletalAnimation>();
    auto const& layers = sys_con.components<components3d::AnimationLayers>();
    auto const& rotations = sys_con.components<components3d::BoneRotations>();
    sys_con.foreach<components3d::Pose, components3d::MeshRenderer>([&](ecs::entity entity, components3d::Pose& pose, components3d::MeshRenderer const& mesh) {
        auto const optional = [](auto const& component) { return component ? &*component : nullptr; };
        if (!pose.model)
            return;
        // Not all of them at the same tick.
        if (auto const& how = layers[entity]; how && how->every > 1 && !pose.bones.empty() && (_tick + static_cast<std::size_t>(entity)) % static_cast<std::size_t>(how->every) != 0)
            anim::hold(pose, dt);
        else
            anim::evaluate(pose, mesh, optional(animations[entity]), optional(layers[entity]), optional(rotations[entity]), dt);
    });

    // Several in a row on the same one: its hitboxes.
    std::optional<ecs::entity> last;
    Mat4 base(1.0f);
    for (auto [entity, attached, global, transform] : sys_con.query<components3d::AttachToBone, ecs::GlobalTransform, ecs::Transform>()) {
        Mat4 socket(1.0f);
        if (global._parent && sys_con.is_entity_valid(*global._parent)) {
            auto& pose = sys_con.get<components3d::Pose>(*global._parent);
            auto& mesh = sys_con.get<components3d::MeshRenderer>(*global._parent);
            if (pose && mesh && pose->model && !pose->bones.empty()) {
                auto const& bones = pose->model->bones;
                if (attached.found < 0 || static_cast<std::size_t>(attached.found) >= bones.size()
                    || bones[static_cast<std::size_t>(attached.found)].name != attached.bone)
                    attached.found = pose->model->find_bone(attached.bone);
                if (attached.found >= 0) {
                    if (last != global._parent) {
                        last = global._parent;
                        base = anim::socket_base(*mesh);
                    }
                    socket = anim::bone_socket(base, pose->bones[static_cast<std::size_t>(attached.found)]);
                } else {
                    warn_missing(*pose->model, attached.bone);
                }
            }
        }
        if (socket == attached.socket)
            continue;
        attached.socket = socket;
        transform.mark_dirty();
    }
}

void PoseSystem::warn_missing(anim::Model const& model, std::string const& bone)
{
    if (_missing.emplace(&model, bone).second)
        std::fprintf(stderr, "PoseSystem: no bone named '%s' in the model\n", bone.c_str());
}

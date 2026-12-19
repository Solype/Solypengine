#include "systems/PoseSystem.hpp"
#include "ecs/Command.hpp"
#include <cstdio>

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
        auto const optional = [](auto& component) { return component ? &*component : nullptr; };
        auto const *layers = optional(sys_con.get<components3d::AnimationLayers>(entity));
        auto const *rotations = optional(sys_con.get<components3d::BoneRotations>(entity));
        if (layers)
            for (auto const& layer : layers->layers)
                if (!layer.from_bone.empty() && pose.model->find_bone(layer.from_bone) < 0)
                    warn_missing(*pose.model, layer.from_bone);
        if (rotations)
            for (auto const& turn : rotations->turns)
                if (pose.model->find_bone(turn.bone) < 0)
                    warn_missing(*pose.model, turn.bone);
        anim::evaluate(pose, mesh, optional(sys_con.get<components3d::SkeletalAnimation>(entity)), layers, rotations, dt);
    }

    for (auto [entity, attached, global, transform] : sys_con.query<components3d::AttachToBone, ecs::GlobalTransform, ecs::Transform>()) {
        Mat4 socket(1.0f);
        if (global._parent && sys_con.is_entity_valid(*global._parent)) {
            auto& pose = sys_con.get<components3d::Pose>(*global._parent);
            auto& mesh = sys_con.get<components3d::MeshRenderer>(*global._parent);
            if (pose && mesh && pose->model && !pose->bones.empty()) {
                if (int const bone = pose->model->find_bone(attached.bone); bone >= 0)
                    socket = anim::bone_socket(pose->bones, *mesh, bone);
                else
                    warn_missing(*pose->model, attached.bone);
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

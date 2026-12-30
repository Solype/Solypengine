#pragma once

#include "animation/Pose.hpp"
#include "components/Transform.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/AssetStore.hpp"
#include <set>
#include <string>
#include <utility>

// Every components3d::Pose, at every tick: after SkeletalAnimationSystem,
// which moves the clocks, and before TransformSystem, which places what is
// attached to a bone. A model is read the first time one is needed.
class PoseSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<components3d::MeshRenderer, components3d::SkeletalAnimation, components3d::AnimationLayers, components3d::BoneRotations, ecs::GlobalTransform>,
        ecs::RWComp<components3d::Pose, components3d::AttachToBone, ecs::Transform>>,
    ecs::Resources<assets::AssetStore, anim::Models>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    void warn_missing(anim::Model const& model, std::string const& bone);

    std::size_t _tick = 0;
    // Said once each.
    std::set<std::pair<anim::Model const *, std::string>> _missing;
};

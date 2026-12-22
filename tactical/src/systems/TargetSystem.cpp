#include "TargetSystem.hpp"
#include "WeaponSystem.hpp"
#include <algorithm>

void TargetSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<WeaponSystem>();
}

void TargetSystem::execute(float dt, Accessor sys, ecs::Command&)
{
    for (auto [entity, target, layers, bones, animation, transform] : sys.query<tactical::Target, components3d::AnimationLayers,
             components3d::BoneRotations, components3d::SkeletalAnimation, ecs::Transform>()) {
        if (layers.layers.empty() || bones.turns.empty())
            continue;
        target.flinch = std::max(target.flinch - dt, 0.0f);
        layers.layers.front().weight = glm::smoothstep(0.0f, 1.0f, target.raised);
        if (target.crippled && !target.down)
            animation.time = std::min(animation.time, tactical::enemy::kCrippledTime);
        // Bent the way it was pushed, in its own axes.
        glm::vec3 const push = glm::inverse(transform.get_local_rotation()) * target.push;
        glm::vec3 const axis = glm::cross(glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(push.x, push.y, 0.0f));
        bones.turns.front().rotation = glm::length(axis) > 0.01f
            ? glm::angleAxis(target.flinch / 0.25f * 0.45f, glm::normalize(axis)) : Quat{ 1.0f, 0.0f, 0.0f, 0.0f };
    }
}

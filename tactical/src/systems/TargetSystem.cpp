#include "TargetSystem.hpp"
#include "WeaponSystem.hpp"
#include <algorithm>
#include <numbers>

void TargetSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<WeaponSystem>();
}

void TargetSystem::execute(float dt, Accessor sys, ecs::Command&)
{
    for (auto [entity, target, bones, transform] : sys.query<tactical::Target, components3d::BoneRotations, ecs::Transform>()) {
        if (bones.turns.size() < 2)
            continue;
        target.flinch = std::max(target.flinch - dt, 0.0f);
        // The arm hangs down: a quarter of a turn and it points ahead.
        bones.turns[1].rotation = glm::angleAxis(-glm::smoothstep(0.0f, 1.0f, target.raised) * std::numbers::pi_v<float> / 2.0f,
            glm::vec3(1.0f, 0.0f, 0.0f));
        // Bent the way it was pushed, in its own axes.
        glm::vec3 const push = glm::inverse(transform.get_local_rotation()) * target.push;
        glm::vec3 const axis = glm::cross(glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(push.x, push.y, 0.0f));
        bones.turns.front().rotation = glm::length(axis) > 0.01f
            ? glm::angleAxis(target.flinch / 0.25f * 0.45f, glm::normalize(axis)) : Quat{ 1.0f, 0.0f, 0.0f, 0.0f };
    }
}

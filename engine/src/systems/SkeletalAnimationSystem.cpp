#include "systems/SkeletalAnimationSystem.hpp"
#include "ecs/Command.hpp"

void SkeletalAnimationSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    for (auto [entity, anim] : sys_con.query<components3d::SkeletalAnimation>()) {
        if (anim.playing)
            anim.time += dt * anim.speed;
    }
    for (auto [entity, animation] : sys_con.query<components3d::AnimationLayers>())
        for (auto& layer : animation.layers)
            if (layer.playing)
                layer.time += dt * layer.speed;
}

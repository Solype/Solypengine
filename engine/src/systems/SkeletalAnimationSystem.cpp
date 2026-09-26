#include "systems/SkeletalAnimationSystem.hpp"
#include "ecs/Command.hpp"

void SkeletalAnimationSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    for (auto [entity, anim] : sys_con.query<components3d::SkeletalAnimation>()) {
        if (anim.playing)
            anim.time += dt * anim.speed;
    }
}

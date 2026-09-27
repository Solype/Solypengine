#include "EnemyDeathSystem.hpp"
#include "ecs/Command.hpp"

void EnemyDeathSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    for (auto [entity, dying] : sys_con.query<bullethell::Dying>()) {
        if (!dying.started) {
            dying.started = true;
            if (auto &velocity = sys_con.get<physics::Velocity>(entity))
                velocity->set(glm::vec2{ 0.0f, 0.0f }, 0.0f);
            if (auto &anim = sys_con.get<components3d::SkeletalAnimation>(entity)) {
                anim->clip = bullethell::robot::kClipDeath;
                anim->time = 0.0f;
                anim->looping = false;
            }
        }

        dying.remaining -= dt;
        if (dying.remaining <= 0.0f)
            command.delete_entity(entity);
    }
}

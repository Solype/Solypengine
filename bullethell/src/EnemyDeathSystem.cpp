#include "EnemyDeathSystem.hpp"
#include "ecs/Command.hpp"
#include <algorithm>

EnemyDeathSystem::EnemyDeathSystem(renderer::AssetId dissolve_shader, bool deletes)
    : _dissolve_shader(dissolve_shader), _deletes(deletes)
{
}

void EnemyDeathSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    for (auto [entity, dying] : sys_con.query<bullethell::Dying>()) {
        if (!dying.started) {
            dying.started = true;
            if (auto &anim = sys_con.get<components3d::SkeletalAnimation>(entity)) {
                anim->clip = bullethell::robot::kClipDeath;
                anim->time = 0.0f;
                anim->looping = false;
            }

            components3d::Material dissolve;
            dissolve.shader = _dissolve_shader;
            dissolve.set("progress", 0.0f);
            dissolve.set("edgeColor", glm::vec3{ 0.3f, 0.9f, 1.0f });
            command.add_component(entity, dissolve);
        }

        dying.remaining -= dt;
        if (dying.remaining <= 0.0f) {
            // A client's copy goes when the server's does.
            if (_deletes)
                command.delete_entity(entity);
            continue;
        }

        // Added through Command on the first frame: there from the second.
        if (auto &material = sys_con.get<components3d::Material>(entity)) {
            float const elapsed = bullethell::kCorpseDuration - dying.remaining;
            float const span = bullethell::kCorpseDuration - bullethell::kDissolveDelay;
            material->set("progress", std::clamp((elapsed - bullethell::kDissolveDelay) / span, 0.0f, 1.0f));
        }
    }
}

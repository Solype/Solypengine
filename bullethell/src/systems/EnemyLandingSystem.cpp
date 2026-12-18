#include "EnemyLandingSystem.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include "NetPlayers.hpp"
#include "EnemyAISystem.hpp"
#include "ecs/Command.hpp"

void EnemyLandingSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(bullethell::simulates_world).after<PhysicsSystem3D>().after<EnemyAISystem>();
}

void EnemyLandingSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto events = sys_con.event<physics::LandedEvent>();
    if (!events.is_valid())
        return;

    for (auto const& landed : events->read()) {
        // Only the first touchdown: a robot landing again after being
        // knocked off a crate just keeps walking.
        auto &enemy = sys_con.get<bullethell::Enemy>(landed.entity);
        if (!enemy || enemy->landed || sys_con.get<bullethell::Dying>(landed.entity))
            continue;
        enemy->landed = true;

        if (auto &anim = sys_con.get<components3d::SkeletalAnimation>(landed.entity)) {
            anim->clip = bullethell::robot::kClipWalking;
            anim->time = 0.0f;
            anim->looping = true;
        }
    }
}

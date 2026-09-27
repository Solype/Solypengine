#include "EnemyLandingSystem.hpp"
#include "ecs/Command.hpp"

void EnemyLandingSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto events = sys_con.event<physics::LandedEvent>();
    if (!events.is_valid())
        return;

    for (auto const& landed : events->read()) {
        if (!sys_con.get<bullethell::Enemy>(landed.entity))
            continue;

        command.add_component(landed.entity, physics::Collider2D{ glm::vec2{10.0f, 10.0f} });
        // The player has no RigidBody, so this only ever resolves against
        // other enemies: without it, a pack chasing the same player point
        // just stacks perfectly on top of each other; with it,
        // CollisionSystem pushes overlapping enemies apart every frame.
        command.add_component(landed.entity, physics::RigidBody{});

        if (auto &anim = sys_con.get<components3d::SkeletalAnimation>(landed.entity)) {
            anim->clip = bullethell::robot::kClipWalking;
            anim->time = 0.0f;
            anim->looping = true;
        }
    }
}

#include "systems/ParticleSystem.hpp"
#include "ecs/Command.hpp"

void ParticleSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    for (auto [entity, particles] : sys_con.query<components3d::Particles>())
        particles.age += dt;
}

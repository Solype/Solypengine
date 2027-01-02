#include "systems/ParticleSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/ParticleMotion.hpp"

void ParticleSystem::execute(float dt, Accessor sys_con, ecs::Command& command)
{
    for (auto [entity, particles] : sys_con.query<components3d::Particles>()) {
        particles.age += dt;
        if (particles.removes && renderer::particles_over(particles))
            command.delete_entity(entity);
    }
}

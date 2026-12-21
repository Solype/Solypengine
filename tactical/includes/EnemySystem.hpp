#pragma once

#include "Level.hpp"
#include "audio/SoundQueue.hpp"
#include "components/RigidBody3D.hpp"
#include "graphics/components3d.hpp"
#include "physics/PhysicsWorld3D.hpp"

// The robots fight back: they see, hear, turn to a player, raise an arm
// and shoot. They stay where they are.
SYSTEM(EnemySystem,
    ecs::Components<ecs::Transform, tactical::Target, tactical::Health, tactical::Stance, tactical::Soldier>,
    ecs::Resources<tactical::Level, physics::PhysicsWorld3D, audio::SoundQueue>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    // A player still up.
    struct Prey {
        ecs::entity entity;
        tactical::Soldier& soldier;
        tactical::Health& health;
        tactical::Stance const& stance;
        glm::vec3 feet;
    };
    static void shoot(Accessor& sys, ecs::Command& command, tactical::Level& level, glm::vec3 muzzle, Prey const& prey, glm::vec3 aimed);
};

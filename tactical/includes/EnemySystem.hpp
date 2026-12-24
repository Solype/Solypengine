#pragma once

#include "Level.hpp"
#include "audio/SoundQueue.hpp"
#include "components/RigidBody3D.hpp"
#include "graphics/components3d.hpp"
#include "physics/PhysicsWorld3D.hpp"

// The robots fight back: they see, hear, turn to a player, raise an arm
// and shoot. Each holds an angle on a door, away from the others, and changes
// rooms from time to time. One comes and looks for whoever they heard or lost,
// two more cover it, the rest watch the door it would come by.
SYSTEM(EnemySystem,
    ecs::Components<ecs::Transform, components3d::SkeletalAnimation, tactical::Crate, tactical::Target, tactical::Health, tactical::Stance, tactical::Soldier>,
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
    // Who is where, for a tick.
    struct Around {
        std::vector<Prey> preys;
        std::vector<glm::vec3> crates;
        std::vector<glm::vec3> robots;
        // Where they are and where they go: nobody else stands near.
        std::vector<std::pair<ecs::entity, glm::vec3>> taken;
        int hunting = 0;
        bool led = false;
        // On their way to another room, calm.
        int strolling = 0;
        // One way a tick for them all: it takes a while to find.
        bool searched = false;
    };
    static void decide(tactical::Level const& level, ecs::entity self, tactical::Target& target, glm::vec3 own, bool seen, Around& around, float dt);
    // Of its room, the one whoever it heard would come by.
    static void watch_door(tactical::Building const& building, tactical::Target& target, glm::vec3 own);
    // How fast it goes now: units a second.
    static float walk(Accessor& sys, tactical::Level const& level, tactical::Target& target, ecs::Transform& transform, Around const& around, float dt);
    static void shoot(Accessor& sys, ecs::Command& command, tactical::Level& level, glm::vec3 muzzle, Prey const& prey, glm::vec3 aimed);
};

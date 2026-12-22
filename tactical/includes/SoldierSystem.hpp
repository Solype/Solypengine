#pragma once

#include "Level.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "input/PlayerInput.hpp"
#include "physics/PhysicsWorld3D.hpp"

// Every player this process moves: the others are the server's. Walks, crouches and climbs over what is low, windows included, from the player's input. Running is heard by the robots.
SYSTEM(SoldierSystem,
    ecs::Components<ecs::Transform, input::PlayerInput, physics::RigidBody3D, tactical::Weapon, tactical::Stance, tactical::Health, tactical::Soldier, physics::Collider3D>,
    ecs::Resources<tactical::Level, physics::PhysicsWorld3D>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    struct Body {
        tactical::Soldier& soldier;
        input::PlayerInput const& input;
        physics::RigidBody3D& body;
        tactical::Weapon const& weapon;
        tactical::Stance& stance;
        ecs::Transform& transform;
        physics::Collider3D& collider;
        bool down;
    };
    static void move(Accessor& sys, tactical::Level& level, Body const& self, float dt);
};

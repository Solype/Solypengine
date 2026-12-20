#pragma once

#include "Level.hpp"
#include "audio/SoundQueue.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"
#include "physics/PhysicsWorld3D.hpp"

// The player's weapon and charges: what is shot, what it does, and how the
// weapon is held.
SYSTEM(WeaponSystem,
    ecs::Components<ecs::Transform, input::PlayerInput, physics::RigidBody3D, components3d::SkeletalAnimation,
        physics::Collider3D, tactical::Weapon, tactical::WeaponModel, tactical::Charge, tactical::Target, tactical::Hitbox>,
    ecs::Resources<tactical::Level, physics::PhysicsWorld3D, audio::SoundQueue>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    struct Context {
        Accessor& sys;
        ecs::Command& command;
        tactical::Level& level;
        glm::vec3 eye;
        glm::vec3 look;
    };
    static void shoot(Context& context, tactical::Weapon& weapon, input::PlayerInput& input);
    static void hit(Context& context, ecs::entity entity, glm::vec3 point, glm::vec3 normal, glm::vec3 direction, float strength);
    static void damage(Context& context, ecs::entity target, tactical::BodyPart part, float amount, glm::vec3 direction);
    static void place_charge(Context& context, tactical::Weapon& weapon);
    static void blow_charges(Context& context, float dt);
    static void collapse(Context& context);
    static void hold(Context& context, tactical::Weapon& weapon, input::PlayerInput const& input, float dt);
    // Muffled by the walls in between.
    static void play(Context& context, renderer::AssetId sound, glm::vec3 point, float volume, float reach);
};

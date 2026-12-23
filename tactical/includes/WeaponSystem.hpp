#pragma once

#include "Level.hpp"
#include "audio/SoundQueue.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"
#include "physics/PhysicsWorld3D.hpp"
#include <optional>

// The players' weapons and charges: what is shot, what it does, and how the
// weapon is held. On a client, only what its own player sees at once (Net.hpp).
SYSTEM(WeaponSystem,
    ecs::Components<ecs::Transform, input::PlayerInput, physics::RigidBody3D, components3d::SkeletalAnimation,
        physics::Collider3D, tactical::Weapon, tactical::WeaponModel, tactical::Charge, tactical::Target, tactical::Hitbox, tactical::Stance, tactical::Health, tactical::Soldier, net::Owner>,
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
        tactical::Soldier *soldier = nullptr;
        ecs::entity self{ 0, 0 };
        bool here = false; // played on this machine
        // The tick its player saw as it shot (Moved::seen). 0: now.
        double seen = 0.0;
    };
    // One player, for a tick.
    static void use(Context& context, tactical::Weapon& weapon, input::PlayerInput& input, float dt);
    static void shoot(Context& context, tactical::Weapon& weapon, input::PlayerInput& input);
    // One bullet, or pellet, up to what stops it.
    static void fly(Context& context, tactical::Gun const& gun, glm::vec3 muzzle, glm::vec3 direction, tactical::Effect::Kind kind);
    static void hit(Context& context, ecs::entity entity, glm::vec3 point, glm::vec3 normal, glm::vec3 direction, float strength);
    // A bullet or a blow on another player.
    struct Mate {
        ecs::entity entity;
        glm::vec3 point;
        tactical::BodyPart part;
    };
    static std::optional<Mate> find_mate(Context& context, glm::vec3 from, glm::vec3 direction, float reach);
    static void hit_mate(Context& context, Mate const& mate, float amount, glm::vec3 direction);
    static void damage(Context& context, ecs::entity target, tactical::BodyPart part, float amount, glm::vec3 direction);
    // Without a noise, what is close and doesn't know.
    static bool take_down(Context& context, bool asked);
    // With the weapon itself: a robot, a player, or a hole in what breaks.
    static void strike(Context& context, tactical::Weapon& weapon);
    static void place_charge(Context& context, tactical::Weapon& weapon);
    static void blow_charges(Accessor& sys, ecs::Command& command, tactical::Level& level, float dt);
    static void hold(Context& context, tactical::Weapon& weapon, input::PlayerInput const& input, float dt);
    // Muffled by the walls in between.
    static void play(Context& context, renderer::AssetId sound, glm::vec3 point, float volume, float reach);
};

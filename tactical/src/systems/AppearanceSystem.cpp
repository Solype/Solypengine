#include "AppearanceSystem.hpp"
#include "Net.hpp"
#include "NetSendSystem.hpp"
#include <cmath>
#include <numbers>

using namespace tactical;

namespace {

constexpr int kRunning = 6;
constexpr int kWalking = 10;

// In the hand of an enemy: its barrel ahead when Clip kPointing is.
glm::vec3 const kInHand(0.0f, 0.0f, 8.0f);
glm::quat const kInHandTurn(0.5365f, -0.5480f, -0.4682f, 0.4390f);
constexpr float kPistolScale = 12.0f;

renderer::Color const kTeam = renderer::Color::from_rgba8(120, 190, 255);

}

void AppearanceSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(has_screen).after<NetSendSystem>();
}

void AppearanceSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto locked = sys.resource<Level>().operator->();
    Level const* const level = locked.operator->();

    for (auto [entity, body, transform] : sys.query<SoldierBody, ecs::Transform>()) {
        if (!sys.is_entity_valid(body.soldier) || !sys.get<Soldier>(body.soldier)) {
            command.delete_entity(entity);
            continue;
        }
        SoldierState const& state = sys.get<Soldier>(body.soldier)->state;
        bool const down = state.health <= 0.0f;
        glm::quat const yaw = glm::angleAxis(state.yaw + std::numbers::pi_v<float> / 2.0f, glm::vec3(0.0f, 0.0f, 1.0f));
        // To its right, around its forward, from the hips: as its eyes.
        glm::quat const lean = glm::angleAxis(down ? 0.0f : state.lean * kLeanAngle, glm::vec3(0.0f, 1.0f, 0.0f));
        if (body.weapon) {
            Stance const stance{ .crouch = state.crouch };
            glm::vec3 const hips(0.0f, 0.0f, hip_height(stance));
            transform.set_local_position(yaw * (hips + lean * (glm::vec3(16.0f, -38.0f, down ? -500.0f : eye_height(stance) - 45.0f) - hips)));
            transform.set_local_rotation(yaw * lean * glm::angleAxis(glm::radians(state.pitch), glm::vec3(1.0f, 0.0f, 0.0f)));
            continue;
        }
        transform.set_local_rotation(yaw);
        if (auto& bones = sys.get<components3d::BoneRotations>(entity); bones && !bones->turns.empty())
            bones->turns.front().rotation = lean;
        if (auto& mesh = sys.get<components3d::MeshRenderer>(entity))
            mesh->scale = robot::kScale * glm::mix(1.0f, 0.65f, state.crouch);
        if (auto& animation = sys.get<components3d::SkeletalAnimation>(entity)) {
            int const clip = down ? robot::kDeath : state.pace == 2 ? kRunning : state.pace == 1 ? kWalking : robot::kIdle;
            if (animation->clip != clip) {
                animation->clip = clip;
                animation->time = 0.0f;
                animation->looping = !down;
            }
        }
    }

    for (auto [entity, soldier] : sys.query<Soldier>()) {
        if (entity == level->player)
            continue;
        bool dressed = false;
        for (auto [other, body] : sys.query<SoldierBody>())
            dressed = dressed || body.soldier == entity;
        if (dressed)
            continue;
        if (!sys.get<ecs::GlobalTransform>(entity))
            if (auto& transform = sys.get<ecs::Transform>(entity)) {
                command.add_component(entity, placed(*transform));
                physics::Collider3D collider = physics::Collider3D::capsule(kPlayerRadius, kPlayerHeight * 0.5f);
                collider.offset = { 0.0f, 0.0f, kPlayerHeight * 0.5f };
                collider.channels = channel::kSolid;
                command.add_component(entity, std::move(collider));
            }
        ecs::GlobalTransform attached;
        attached._parent = entity;
        components3d::MeshRenderer mesh = robot_mesh(*level);
        mesh.tint = kTeam;
        command.create_entity(ecs::GlobalTransform(attached), ecs::Transform{}, std::move(mesh),
            components3d::SkeletalAnimation{ .clip = robot::kIdle, .fade = 0.15f }, components3d::Pose{}, bent_back(),
            SoldierBody{ .soldier = entity });
        command.create_entity(ecs::GlobalTransform(attached), ecs::Transform{},
            components3d::Cuboid{ glm::vec3(5.0f, 8.0f, 60.0f), renderer::Color::from_rgba8(38, 40, 46), 0.4f },
            SoldierBody{ .soldier = entity, .weapon = true });
    }

    for (auto [entity, weapon] : sys.query<HeldWeapon>())
        if (!sys.is_entity_valid(weapon.by) || !sys.get<Target>(weapon.by))
            command.delete_entity(entity);
    for (auto [entity, target] : sys.query<Target>()) {
        bool armed = false;
        for (auto [other, weapon] : sys.query<HeldWeapon>())
            armed = armed || weapon.by == entity;
        if (armed)
            continue;
        ecs::GlobalTransform attached;
        attached._parent = entity;
        components3d::MeshRenderer mesh;
        mesh.model = level->enemy_weapon;
        mesh.rotation = { 0.0f, 90.0f, 0.0f };
        mesh.scale = kPistolScale;
        command.create_entity(std::move(attached), at(kInHand, kInHandTurn), std::move(mesh), components3d::AttachToBone{ "Wrist.R" },
            components3d::NotOccluding{}, HeldWeapon{ .by = entity });
    }

    if (level->simulates())
        return;
    for (auto [entity, target, transform] : sys.query<Target, ecs::Transform>()) {
        if (!sys.get<components3d::MeshRenderer>(entity)) {
            command.add_component(entity, placed(transform));
            command.add_component(entity, enemy_mesh(*level, target.look));
            command.add_component(entity, components3d::Pose{});
            command.add_component(entity, enemy_layers());
            command.add_component(entity, bent_back());
            command.add_component(entity, enemy_collider());
        } else if (auto& collider = sys.get<physics::Collider3D>(entity)) {
            collider->channels = target.down ? 0u : channel::kSolid;
        }
    }
    for (auto [entity, crate, transform] : sys.query<Crate, ecs::Transform>())
        if (!sys.get<components3d::Cuboid>(entity)) {
            command.add_component(entity, placed(transform));
            command.add_component(entity, crate_look());
            command.add_component(entity, crate_collider());
        }
    for (auto [entity, charge, transform] : sys.query<Charge, ecs::Transform>())
        if (!sys.get<components3d::Cuboid>(entity)) {
            command.add_component(entity, placed(transform));
            command.add_component(entity, charge_look(charge.normal));
        }
}

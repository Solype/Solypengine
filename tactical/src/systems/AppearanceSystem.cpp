#include "AppearanceSystem.hpp"
#include "Net.hpp"
#include "NetSendSystem.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

using namespace tactical;

namespace {

// In the hand of an enemy: its barrel ahead when Clip kPointing is.
glm::vec3 const kInHand(0.0f, 0.0f, 8.0f);
glm::quat const kInHandTurn(0.5365f, -0.5480f, -0.4682f, 0.4390f);
// Where this player sees its own body while it picks its look: ahead, to the
// right of the menu and of its rifle.
glm::vec3 shown_at(float yaw)
{
    glm::vec3 const ahead(std::cos(yaw), std::sin(yaw), 0.0f);
    return ahead * 260.0f + glm::vec3(-ahead.y, ahead.x, 0.0f) * 165.0f;
}

constexpr float kPistolScale = 12.0f;

// In those of a player: as printed by models/make_player.py.
// Where: Gun::in_hands.
glm::quat const kGunInHandsTurn(0.4763f, -0.6010f, -0.5115f, 0.3877f);


// The upper body: player::Hold, each over those before.
components3d::AnimationLayers held()
{
    components3d::AnimationLayers over;
    for (int i = 0; i < player::kHolds; ++i)
        over.layers.push_back({ .clip = kGuns[0].clip + i, .from_bone = "Abdomen", .weight = i == player::AtHip ? 1.0f : 0.0f });
    return over;
}

template <typename Layers>
void hold(Layers& layers, SoldierState const& state, SoldierBody const& body, float dt)
{
    Gun const& gun = kGuns[gun_in(state.style.loadout, state.slot)];
    bool const down = state.health <= 0.0f;
    float const aim = glm::smoothstep(0.0f, 1.0f, state.aim);
    for (int i = 0; i < player::kHolds; ++i)
        layers[static_cast<std::size_t>(i)].clip = gun.clip + i;
    auto const toward = [&](float weight, bool wanted, float seconds) { return std::clamp(weight + (wanted ? dt : -dt) / seconds, 0.0f, 1.0f); };
    auto& sprint = layers[player::Sprinting];
    auto& reload = layers[player::Reloading];
    // From the start of each.
    if (reload.weight <= 0.0f)
        reload.time = 0.0f;
    reload.looping = false;
    reload.speed = 1.0f / gun.reload;
    // Down at once: the arms fall with the rest.
    layers[player::AtHip].weight = down ? 0.0f : 1.0f;
    layers[player::AtHipCrouched].weight = down ? 0.0f : state.crouch;
    // In all, `aim` for these two, `crouch` of it for the last.
    float const both = aim * state.crouch;
    layers[player::Aimed].weight = down || both >= 1.0f ? 0.0f : aim * (1.0f - state.crouch) / (1.0f - both);
    layers[player::AimedCrouched].weight = down ? 0.0f : both;
    // Low and swinging, in step with the legs; also to take the other gun.
    sprint.weight = down ? 0.0f : std::max(toward(sprint.weight, state.pace == 3 && state.crouch < 0.5f, 0.15f), glm::smoothstep(0.0f, 0.6f, body.drawing));
    reload.weight = down ? 0.0f : toward(reload.weight, state.reloading, 0.15f);
}

// The legs. As far a step as the clips make (make_player.py), so that the feet
// don't slide, and from one way to another without starting it again.
void walk(components3d::SkeletalAnimation& animation, SoldierState const& state, SoldierBody const& body)
{
    constexpr std::array<float, 4> kSpeeds{ 0.0f, 170.0f, 330.0f, 480.0f }; // of each pace, cm a second
    bool const down = state.health <= 0.0f;
    bool const low = state.crouch > 0.5f;
    bool const steps = !down && state.pace > 0 && (low || body.in_the_air < 0.1f);
    float const reach = low ? 145.0f : state.pace == 1 ? 180.0f : 240.0f; // cm a cycle
    int const clip = down ? player::kDeath
        : steps ? (low ? player::kCrouchWalk : state.pace == 1 ? player::kWalk : player::kRun) + state.way
        : low ? player::kCrouch : body.in_the_air >= 0.1f ? player::kAir : player::kIdle;
    animation.speed = steps ? kSpeeds[state.pace] / reach : 1.0f;
    if (animation.clip == clip)
        return;
    bool const stepped = animation.clip >= player::kWalk && animation.clip < player::kCrouch;
    animation.time = steps && stepped ? std::fmod(animation.time, 1.0f) : 0.0f;
    animation.clip = clip;
    animation.looping = !down;
}
}

void AppearanceSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(has_screen).after<NetSendSystem>();
}

void AppearanceSystem::execute(float dt, Accessor sys, ecs::Command& command)
{
    auto locked = sys.resource<Level>().operator->();
    Level const* const level = locked.operator->();

    for (auto [entity, body, transform] : sys.query<SoldierBody, ecs::Transform>()) {
        if (!sys.is_entity_valid(body.soldier) || !sys.get<Soldier>(body.soldier)) {
            command.delete_entity(entity);
            continue;
        }
        SoldierState state = sys.get<Soldier>(body.soldier)->state;
        if (body.soldier == level->player) {
            // This one's, in front of its eyes and turned to them.
            if (level->screen != Screen::Style) {
                command.delete_entity(entity);
                continue;
            }
            transform.set_local_position(shown_at(state.yaw));
            state = { .yaw = state.yaw + std::numbers::pi_v<float> + 0.2f, .style = level->style };
        }
        if (auto& colors = sys.get<components3d::MaterialColors>(entity))
            *colors = body_colors(state.style);
        bool const down = state.health <= 0.0f;
        // One round less in the same gun: a shot.
        body.kick = body.slot == state.slot && state.ammo < body.ammo ? 1.0f : std::max(body.kick - dt / 0.12f, 0.0f);
        body.drawing = body.slot != state.slot ? 1.0f : std::max(body.drawing - dt / 0.35f, 0.0f);
        body.ammo = state.ammo;
        body.slot = state.slot;
        body.in_the_air = state.in_the_air ? body.in_the_air + dt : 0.0f;
        glm::quat const yaw = glm::angleAxis(state.yaw + std::numbers::pi_v<float> / 2.0f, glm::vec3(0.0f, 0.0f, 1.0f));
        // To its right, around its forward, from the hips: as its eyes.
        glm::quat const lean = glm::angleAxis(down ? 0.0f : state.lean * kLeanAngle, glm::vec3(0.0f, 1.0f, 0.0f));
        transform.set_local_rotation(yaw);
        // Then up or down, a third of it at each of the back's bones: around a
        // level axis, for the barrel to go where they look.
        glm::quat const third = glm::angleAxis(down ? 0.0f : glm::radians(state.pitch) / 3.0f, glm::vec3(1.0f, 0.0f, 0.0f));
        if (auto& bones = sys.get<components3d::BoneRotations>(entity))
            bones->turns = { { "Abdomen", third * lean }, { "Torso", third }, { "Chest", third * glm::angleAxis(0.05f * body.kick, glm::vec3(1.0f, 0.0f, 0.0f)) } };
        if (auto& layers = sys.get<components3d::AnimationLayers>(entity); layers && layers->layers.size() == player::kHolds)
            hold(layers->layers, state, body, dt);
        if (auto& animation = sys.get<components3d::SkeletalAnimation>(entity)) {
            walk(*animation, state, body);
            if (auto& layers = sys.get<components3d::AnimationLayers>(entity); layers && layers->layers.size() == player::kHolds && state.pace == 3)
                layers->layers[player::Sprinting].time = animation->time;
        }
    }

    for (auto [entity, soldier] : sys.query<Soldier>()) {
        bool const own = entity == level->player;
        if (own && level->screen != Screen::Style)
            continue;
        bool dressed = false;
        for (auto [other, body] : sys.query<SoldierBody>())
            dressed = dressed || body.soldier == entity;
        if (dressed)
            continue;
        if (!own && !sys.get<ecs::GlobalTransform>(entity))
            if (auto& transform = sys.get<ecs::Transform>(entity)) {
                command.add_component(entity, placed(*transform));
                physics::Collider3D collider = physics::Collider3D::capsule(kPlayerRadius, kPlayerHeight * 0.5f);
                collider.offset = { 0.0f, 0.0f, kPlayerHeight * 0.5f };
                collider.channels = channel::kSolid;
                command.add_component(entity, std::move(collider));
            }
        ecs::GlobalTransform attached;
        attached._parent = entity;
        // This one's there at once: anywhere else, it is over the camera.
        ecs::Transform where;
        if (own)
            where.set_local_position(shown_at(soldier.state.yaw));
        command.create_entity(std::move(attached), std::move(where), soldier_mesh(*level),
            components3d::SkeletalAnimation{ .clip = player::kIdle, .fade = 0.15f }, components3d::Pose{}, bent_back(),
            held(),
            components3d::MaterialColors{}, SoldierBody{ .soldier = entity, .ammo = soldier.state.ammo, .slot = soldier.state.slot });
    }

    for (auto [entity, weapon] : sys.query<HeldWeapon>()) {
        if (!sys.is_entity_valid(weapon.by) || !(sys.get<Target>(weapon.by) || sys.get<SoldierBody>(weapon.by))) {
            command.delete_entity(entity);
            continue;
        }
        auto& body = sys.get<SoldierBody>(weapon.by);
        if (!body || !sys.is_entity_valid(body->soldier) || !sys.get<Soldier>(body->soldier))
            continue;
        // Not the robots': without colors of their own, theirs are drawn together.
        SoldierState const& state = sys.get<Soldier>(body->soldier)->state;
        bool const own = body->soldier == level->player;
        Style const& style = own ? level->style : state.style;
        int const slot = own ? 0 : state.slot;
        std::size_t const gun = gun_in(style.loadout, slot);
        if (auto& mesh = sys.get<components3d::MeshRenderer>(entity))
            mesh->model = weapon.sight ? level->sights[sight_in(style.loadout, slot)] : level->guns[gun];
        if (auto& in_hand = sys.get<ecs::Transform>(entity))
            in_hand->set_local_position(kGuns[gun].in_hands);
        if (weapon.sight) {
            if (auto& mesh = sys.get<components3d::MeshRenderer>(entity))
                mesh->scale = player::kGunScale * kGuns[gun].sight_size;
            continue;
        }
        if (auto& colors = sys.get<components3d::MaterialColors>(entity))
            *colors = weapon_colors(style);
        else
            command.add_component(entity, weapon_colors(style));
    }
    // In this one's own hands.
    if (auto& weapon = sys.get<Weapon>(level->player)) {
        std::size_t const gun = gun_in(weapon->loadout, weapon->slot);
        std::size_t const sight = sight_in(weapon->loadout, weapon->slot);
        // Through a scope, one doesn't see the gun.
        bool const seen = !kSights[sight].scope || weapon->aim < 0.9f;
        for (auto [entity, on_it, mesh] : sys.query<SightModel, components3d::MeshRenderer>()) {
            mesh.model = seen ? level->sights[sight] : level->scope_view;
            mesh.scale = player::kGunScale * (seen ? kGuns[gun].sight_size : 1.0f);
        }
        for (auto [entity, mesh, colors] : sys.query<components3d::MeshRenderer, components3d::MaterialColors>()) {
            if (sys.get<SoldierBody>(entity) || sys.get<HeldWeapon>(entity))
                continue;
            bool const arms = !sys.get<WeaponModel>(entity);
            colors = arms ? body_colors(level->style) : weapon_colors(level->style);
            mesh.model = !seen ? renderer::AssetId{ 0 } : arms ? level->arms[gun] : level->guns[gun];
        }
    }
    auto const arm = [&](ecs::entity by, ecs::Transform&& in_hand, components3d::MeshRenderer&& mesh, bool sight = false) {
        for (auto [other, weapon] : sys.query<HeldWeapon>())
            if (weapon.by == by && weapon.sight == sight)
                return;
        ecs::GlobalTransform attached;
        attached._parent = by;
        command.create_entity(std::move(attached), std::move(in_hand), std::move(mesh), components3d::AttachToBone{ "Wrist.R" },
            components3d::NotOccluding{}, HeldWeapon{ .by = by, .sight = sight });
    };
    for (auto [entity, body] : sys.query<SoldierBody>())
        for (bool const sight : { false, true })
            arm(entity, at(kGuns[0].in_hands, kGunInHandsTurn), gun_mesh(*level, 0), sight);
    for (auto [entity, target] : sys.query<Target>()) {
        components3d::MeshRenderer mesh;
        mesh.model = level->enemy_weapon;
        mesh.rotation = { 0.0f, 90.0f, 0.0f };
        mesh.scale = kPistolScale;
        arm(entity, at(kInHand, kInHandTurn), std::move(mesh));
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

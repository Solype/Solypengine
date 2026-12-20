#include "WeaponSystem.hpp"
#include "Controls.hpp"
#include "Effects.hpp"
#include "SoldierSystem.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include <algorithm>
#include <numbers>

using namespace tactical;

namespace {

constexpr float kShotInterval = 0.1f;
constexpr float kReloadTime = 1.8f;
constexpr float kReach = 6000.0f;
// Soft walls a bullet goes through, weaker each time.
constexpr int kPierced = 2;
constexpr float kAfterWall = 0.6f;
constexpr float kChargeReach = 220.0f;
constexpr float kBlast = 220.0f;

float toward(float value, float goal, float most)
{
    return value + std::clamp(goal - value, -most, most);
}

}

void WeaponSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<SoldierSystem>().after<PhysicsSystem3D>();
}

void WeaponSystem::execute(float dt, Accessor sys, ecs::Command& command)
{
    if (dt <= 0.0f)
        return;
    auto locked = sys.resource<Level>().operator->();
    Level& level = *locked.operator->();
    auto& input = sys.get<input::PlayerInput>(level.player);
    auto& transform = sys.get<ecs::Transform>(level.player);
    auto& weapon = sys.get<Weapon>(level.player);
    if (!input || !transform || !weapon)
        return;

    Context context{ sys, command, level, transform->get_local_position() + glm::vec3(0.0f, 0.0f, kEyeHeight),
        controls::look_direction(*input) };

    weapon->cooldown = std::max(weapon->cooldown - dt, -dt);
    if (weapon->reloading > 0.0f) {
        weapon->reloading -= dt;
        if (weapon->reloading <= 0.0f) {
            weapon->reloading = 0.0f;
            weapon->ammo = Weapon::kMagazine;
        }
    } else if (weapon->ammo < Weapon::kMagazine
        && (input->just_pressed(controls::kReload) || (weapon->ammo == 0 && input->just_pressed(controls::kFire)))) {
        weapon->reloading = kReloadTime;
        if (auto sounds = sys.resource<audio::SoundQueue>(); sounds.is_valid())
            sounds->play(level.sounds.reload);
    } else if (input->held(controls::kFire) && weapon->cooldown < dt * 0.5f && weapon->ammo > 0) {
        // To the nearest tick, on average at the right rate.
        weapon->cooldown += kShotInterval;
        shoot(context, *weapon, *input);
    }
    if (input->just_pressed(controls::kCharge))
        place_charge(context, *weapon);
    blow_charges(context, dt);
    hold(context, *weapon, *input, dt);
}

void WeaponSystem::play(Context& context, renderer::AssetId sound, glm::vec3 point, float volume, float reach)
{
    auto sounds = context.sys.resource<audio::SoundQueue>();
    if (!sounds.is_valid())
        return;
    glm::vec3 const way = point - context.eye;
    // Short of what made the sound, which may be on a wall.
    bool const muffled = context.level.building.trace(context.eye, way, glm::length(way) - kBlock).has_value();
    sounds->play(sound, point, { .volume = volume, .pitch = random_between(0.94f, 1.06f), .min_distance = 250.0f,
        .max_distance = reach, .occlusion = muffled ? 0.55f : 0.0f });
}

void WeaponSystem::shoot(Context& context, Weapon& weapon, input::PlayerInput& input)
{
    Level& level = context.level;
    --weapon.ammo;
    ++level.shots;
    float const spread = weapon.aim > 0.9f ? 0.0f : 0.02f;
    glm::vec3 const direction = glm::normalize(context.look + random_in_cube(spread));

    if (auto sounds = context.sys.resource<audio::SoundQueue>(); sounds.is_valid())
        sounds->play(level.sounds.shot, { .volume = 0.6f, .pitch = random_between(0.96f, 1.04f) });
    flash(context.command, context.eye + context.look * 70.0f, 500.0f, 0.04f);

    glm::vec3 from = context.eye;
    float strength = 1.0f;
    for (int walls = 0;; ++walls) {
        auto const wall = level.building.trace(from, direction, kReach);
        std::optional<physics::RayHit3D> other;
        if (auto world = context.sys.resource<physics::PhysicsWorld3D>(); world.is_valid())
            other = world->raycast(from, direction, wall ? wall->distance : kReach, channel::kHitbox | channel::kShot, true);
        if (other) {
            hit(context, context.sys.entity_from_index(other->id), other->point, other->normal, direction, strength);
            break;
        }
        if (!wall)
            break;
        play(context, level.sounds.impact, wall->point, 0.5f, 2500.0f);
        auto const block = level.building.shoot_out(wall->block);
        if (!block) {
            leave_mark(context.command, wall->point, wall->normal);
            break;
        }
        throw_blocks(context.command, { *block }, direction, 260.0f);
        collapse(context);
        if (walls == kPierced)
            break;
        from = wall->point;
        strength *= kAfterWall;
    }

    weapon.kick = std::min(weapon.kick + 1.0f, 2.0f);
    float& pitch = input.axes[controls::kPitchAxis];
    pitch = std::max(pitch - random_between(0.3f, 0.6f), -controls::kMaxPitch);
    input.axes[controls::kYawAxis] += random_between(-0.005f, 0.005f);
}

void WeaponSystem::hit(Context& context, ecs::entity entity, glm::vec3 point, glm::vec3 normal, glm::vec3 direction, float strength)
{
    if (auto& hitbox = context.sys.get<Hitbox>(entity)) {
        ++context.level.shots_hit;
        play(context, context.level.sounds.hit, point, 0.8f, 2500.0f);
        for (int i = 0; i < 4; ++i)
            throw_piece(context.command, point, 2.5f, renderer::Color::from_rgba8(255, 190, 80), normal * 150.0f + random_in_cube(120.0f), 0.5f);
        damage(context, hitbox->target, hitbox->part, damage_to(hitbox->part) * strength, direction);
        return;
    }
    play(context, context.level.sounds.impact, point, 0.4f, 2000.0f);
    if (auto& body = context.sys.get<physics::RigidBody3D>(entity))
        body->apply_impulse(direction * 160.0f);
    else
        leave_mark(context.command, point, normal);
}

void WeaponSystem::damage(Context& context, ecs::entity entity, BodyPart part, float amount, glm::vec3 direction)
{
    if (!context.sys.is_entity_valid(entity))
        return;
    auto& target = context.sys.get<Target>(entity);
    auto& animation = context.sys.get<components3d::SkeletalAnimation>(entity);
    if (!target || !animation || target->down)
        return;
    target->health -= amount;
    target->flinch = 0.25f;
    target->push = direction;
    auto const play_once = [&animation](int clip) {
        animation->clip = clip;
        animation->time = 0.0f;
        animation->looping = false;
    };
    if (target->health > 0.0f) {
        if (part == BodyPart::Leg && !target->crippled) {
            target->crippled = true;
            play_once(robot::kSitting);
        }
        return;
    }

    target->down = true;
    ++context.level.targets_down;
    play_once(robot::kDeath);
    context.level.tell(part == BodyPart::Head ? "Tir à la tête" : "Cible neutralisée");
    // Nothing stops on it any more.
    if (auto& collider = context.sys.get<physics::Collider3D>(entity))
        collider->channels = 0;
    for (auto [part_entity, hitbox, collider] : context.sys.query<Hitbox, physics::Collider3D>())
        if (hitbox.target == entity)
            collider.channels = 0;
}

void WeaponSystem::collapse(Context& context)
{
    auto const loose = context.level.building.take_loose();
    throw_blocks(context.command, loose, { 0.0f, 0.0f, -1.0f }, 60.0f);
}

void WeaponSystem::place_charge(Context& context, Weapon& weapon)
{
    Level& level = context.level;
    if (weapon.charges <= 0) {
        level.tell("Plus de charge");
        return;
    }
    auto const wall = level.building.trace(context.eye, context.look, kChargeReach);
    if (!wall || std::abs(wall->normal.z) > 0.5f) {
        level.tell("Approche-toi d'un mur");
        return;
    }
    if (wall->material == Material::Hard) {
        level.tell("Mur blindé");
        return;
    }
    --weapon.charges;
    ecs::Transform transform = at(wall->point + wall->normal * 2.0f - glm::vec3(0.0f, 0.0f, 12.0f));
    ecs::GlobalTransform global = placed(transform);
    glm::vec3 const size = std::abs(wall->normal.x) > 0.5f ? glm::vec3{ 5.0f, 24.0f, 34.0f } : glm::vec3{ 34.0f, 24.0f, 5.0f };
    Charge charge;
    charge.block = wall->block;
    charge.normal = wall->normal;
    context.command.create_entity(std::move(global), std::move(transform),
        components3d::Cuboid{ size, renderer::Color::from_rgba8(214, 70, 44), 0.2f }, std::move(charge), LevelPiece{});
}

void WeaponSystem::blow_charges(Context& context, float dt)
{
    Level& level = context.level;
    for (auto [entity, charge] : context.sys.query<Charge>()) {
        charge.left -= dt;
        if (charge.left > 0.0f)
            continue;
        context.command.delete_entity(entity);
        glm::vec3 const center = block_center(charge.block);
        throw_blocks(context.command, level.building.breach(charge.block, charge.normal), -charge.normal, 650.0f);
        collapse(context);
        flash(context.command, center + charge.normal * 40.0f, 1200.0f, 0.12f);
        play(context, level.sounds.breach, center, 1.0f, 8000.0f);

        std::vector<std::pair<ecs::entity, glm::vec3>> caught;
        for (auto [target_entity, target, transform] : context.sys.query<Target, ecs::Transform>()) {
            glm::vec3 const away = transform.get_local_position() - glm::vec3(center.x, center.y, 0.0f);
            // Not through the walls still there.
            glm::vec3 const chest = transform.get_local_position() + glm::vec3(0.0f, 0.0f, 80.0f);
            if (!target.down && glm::length(away) < kBlast
                && !level.building.trace(center, chest - center, glm::length(chest - center)))
                caught.emplace_back(target_entity, glm::normalize(away + glm::vec3(0.0f, 0.0f, 1.0f)));
        }
        for (auto const& [target_entity, away] : caught)
            damage(context, target_entity, BodyPart::Torso, 100.0f, away);
    }
}

void WeaponSystem::hold(Context& context, Weapon& weapon, input::PlayerInput const& input, float dt)
{
    bool const aiming = input.held(controls::kAim) && weapon.reloading <= 0.0f;
    weapon.aim = toward(weapon.aim, aiming ? 1.0f : 0.0f, dt / 0.15f);
    weapon.kick = toward(weapon.kick, 0.0f, dt * 14.0f);
    // Its barrel doesn't go into the walls.
    constexpr float kLength = 85.0f;
    auto const wall = context.level.building.trace(context.eye, context.look, kLength);
    weapon.tucked = toward(weapon.tucked, wall ? 1.0f - wall->distance / kLength : 0.0f, dt / 0.12f);

    float const reload = weapon.reloading > 0.0f
        ? std::sin(std::numbers::pi_v<float> * std::clamp(weapon.reloading / kReloadTime, 0.0f, 1.0f)) : 0.0f;
    float const aim = glm::smoothstep(0.0f, 1.0f, weapon.aim);
    glm::vec3 position = glm::mix(glm::vec3{ 14.0f, -32.0f, -15.0f }, glm::vec3{ 0.0f, -28.0f, -2.0f }, aim);
    position += glm::vec3{ 0.0f, weapon.kick * 1.8f + weapon.tucked * 34.0f, -reload * 10.0f - weapon.tucked * 8.0f };
    // Muzzle down while reloading or against a wall, up with each shot.
    float const down = reload * 0.6f + weapon.tucked * 0.9f - weapon.kick * 0.02f * (1.0f - aim);
    for (auto [entity, model, transform] : context.sys.query<WeaponModel, ecs::Transform>()) {
        transform.set_local_position(position);
        transform.set_local_rotation(glm::angleAxis(down, glm::vec3(1.0f, 0.0f, 0.0f)));
    }
}

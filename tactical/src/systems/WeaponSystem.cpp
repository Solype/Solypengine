#include "WeaponSystem.hpp"
#include "SoldierShape.hpp"
#include "Controls.hpp"
#include "Net.hpp"
#include "Effects.hpp"
#include "SoldierSystem.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include <algorithm>
#include <numbers>

using namespace tactical;

namespace {

constexpr float kReach = 6000.0f;
// Soft walls a bullet goes through, weaker each time.
constexpr int kPierced = 2;
constexpr float kAfterWall = 0.6f;
constexpr float kChargeReach = 220.0f;
constexpr float kBlast = 220.0f;
constexpr float kTakeDownReach = 140.0f;
constexpr float kStrikeReach = 140.0f;
constexpr float kDrawTime = 0.45f;
constexpr float kStrikeTime = 0.45f;
constexpr float kStrikeDamage = 50.0f;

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
    for (auto [entity, soldier, input, transform, weapon, stance, health] :
        sys.query<Soldier, input::PlayerInput, ecs::Transform, Weapon, Stance, Health>()) {
        if (health.left <= 0.0f || level.round == 0)
            continue;
        auto& owner = sys.get<net::Owner>(entity);
        level.by = owner ? owner->client : 0;
        Context context{ sys, command, level, transform.get_local_position() + eyes_of(stance),
            controls::look_direction(input), &soldier, entity, entity == level.player };
        for (Moved const& moved : soldier.moves)
            if (level.by != 0 && moved.round == level.round && moved.tick == static_cast<std::uint32_t>(input.tick))
                context.seen = moved.seen;
        use(context, weapon, input, dt);
    }
    level.by = 0;
    if (level.simulates())
        blow_charges(sys, command, level, dt);
}

void WeaponSystem::use(Context& context, Weapon& held, input::PlayerInput& given, float dt)
{
    Weapon *const weapon = &held;
    input::PlayerInput *const input = &given;
    bool const real = context.level.simulates();
    int const wanted = input->just_pressed(controls::kPrimary) ? 0 : input->just_pressed(controls::kSecondary) ? 1 : weapon->slot;
    if (wanted != weapon->slot) {
        swap(*weapon);
        weapon->drawing = 1.0f;
    }
    weapon->drawing = std::max(weapon->drawing - dt / kDrawTime, 0.0f);
    Gun const& gun = gun_of(*weapon);
    weapon->cooldown = std::max(weapon->cooldown - dt, -dt);
    if (weapon->reloading > 0.0f) {
        weapon->reloading -= dt;
        if (weapon->reloading <= 0.0f) {
            weapon->reloading = 0.0f;
            weapon->ammo = gun.magazine;
        }
    } else if (weapon->ammo < gun.magazine
        && (input->just_pressed(controls::kReload) || (weapon->ammo == 0 && input->just_pressed(controls::kFire)))) {
        weapon->reloading = gun.reload;
        if (auto sounds = context.sys.resource<audio::SoundQueue>(); sounds.is_valid() && context.here)
            sounds->play(context.level.sounds.reload);
    } else if ((gun.automatic ? input->held(controls::kFire) : input->just_pressed(controls::kFire)) && weapon->swing <= 0.0f
        && weapon->drawing <= 0.0f && weapon->cooldown < dt * 0.5f && weapon->ammo > 0) {
        // To the nearest tick, on average at the right rate.
        weapon->cooldown += gun.interval;
        shoot(context, *weapon, *input);
    }
    weapon->swing = std::max(weapon->swing - dt / kStrikeTime, 0.0f);
    bool const blow = input->just_pressed(controls::kMelee) && weapon->swing <= 0.0f;
    // From behind, in silence, rather than a blow.
    if (!(real && take_down(context, blow)) && blow)
        strike(context, *weapon);
    if (real) {
        if (input->just_pressed(controls::kCharge))
            place_charge(context, *weapon);
    }
    hold(context, *weapon, *input, dt);
}

void WeaponSystem::play(Context& context, renderer::AssetId sound, glm::vec3 point, float volume, float reach)
{
    play_at(context.sys, context.level, sound, point, volume, reach);
}

void WeaponSystem::shoot(Context& context, Weapon& weapon, input::PlayerInput& input)
{
    Level& level = context.level;
    --weapon.ammo;
    level.shots += level.simulates();
    level.noises.push_back({ context.eye, 1500.0f });
    Gun const& gun = gun_of(weapon);
    glm::vec3 const muzzle = context.eye + context.look * 70.0f - glm::vec3(0.0f, 0.0f, 15.0f);
    if (!context.here)
        play(context, level.sounds.shot, muzzle, 0.9f, 5000.0f);
    else if (auto sounds = context.sys.resource<audio::SoundQueue>(); sounds.is_valid())
        sounds->play(level.sounds.shot, { .volume = 0.6f, .pitch = random_between(0.96f, 1.04f) });
    flash(context.command, context.eye + context.look * 70.0f, 500.0f, 0.04f);
    // Pellets spread however one aims.
    float const spread = gun.pellets == 1 && weapon.aim > 0.9f ? 0.0f : gun.spread;
    for (int i = 0; i < gun.pellets; ++i)
        fly(context, gun, muzzle, glm::normalize(context.look + random_in_cube(spread)), i == 0 ? Effect::Kind::Shot : Effect::Kind::Pellet);
    // The recoil is in what its player sends.
    if (!context.here)
        return;
    weapon.kick = std::min(weapon.kick + gun.kick, std::max(2.0f, gun.kick));
    float& pitch = input.axes[controls::kPitchAxis];
    pitch = std::max(pitch - random_between(0.3f, 0.6f) * gun.kick, -controls::kMaxPitch);
    input.axes[controls::kYawAxis] += random_between(-0.005f, 0.005f) * gun.kick;
}

void WeaponSystem::fly(Context& context, Gun const& gun, glm::vec3 muzzle, glm::vec3 direction, Effect::Kind kind)
{
    Level& level = context.level;
    Effect shown{ .kind = kind, .by = level.by, .from = muzzle, .to = context.eye + direction * kReach };
    glm::vec3 from = context.eye;
    float strength = gun.damage;
    for (int walls = 0;; ++walls) {
        auto const wall = level.building.trace(from, direction, kReach);
        std::optional<physics::RayHit3D> other;
        if (auto world = context.sys.resource<physics::PhysicsWorld3D>(); world.is_valid())
            other = world->raycast(from, direction, wall ? wall->distance : kReach, channel::kHitbox | channel::kShot, true);
        float const reach = other ? other->distance : wall ? wall->distance : kReach;
        if (auto const mate = find_mate(context, from, direction, reach)) {
            shown.to = mate->point;
            hit_mate(context, *mate, damage_to(mate->part) * strength, direction);
            break;
        }
        if (other) {
            ecs::entity const struck = context.sys.entity_from_index(other->id);
            shown.to = other->point;
            if (!context.sys.get<Hitbox>(struck))
                shown.normal = other->normal;
            hit(context, struck, other->point, other->normal, direction, strength);
            break;
        }
        if (!wall)
            break;
        shown.to = wall->point;
        play(context, level.sounds.impact, wall->point, 0.5f, 2500.0f);
        if (!breaks(wall->material)) {
            leave_mark(context.command, level, wall->point, wall->normal);
            shown.normal = wall->normal;
            break;
        }
        // What breaks is the server's to say.
        if (!level.simulates()) {
            leave_mark(context.command, level, wall->point, wall->normal);
            break;
        }
        from = wall->point;
        if (!break_block(context.command, level, *wall, direction, gun.punch)) {
            // It holds, and the bullet goes on behind.
            Building::Exit const exit = level.building.through(wall->block, wall->point, direction);
            leave_mark(context.command, level, wall->point, wall->normal);
            leave_exit(context.command, level, wall->block, exit);
            level.effects.push_back({ .kind = Effect::Kind::Pierce, .by = level.by, .from = wall->point, .to = wall->point + direction, .normal = wall->normal });
            from = exit.point + direction * 0.05f;
        }
        if (walls == kPierced)
            break;
        strength *= kAfterWall;
    }

    level.effects.push_back(shown);
    if (!context.here && glm::length(shown.to - muzzle) > 1.0f)
        tracer(context.command, muzzle, glm::normalize(shown.to - muzzle), glm::length(shown.to - muzzle));
}

void WeaponSystem::hit(Context& context, ecs::entity entity, glm::vec3 point, glm::vec3 normal, glm::vec3 direction, float strength)
{
    if (auto& hitbox = context.sys.get<Hitbox>(entity)) {
        ++context.level.shots_hit;
        if (context.soldier)
            ++context.soldier->hits;
        play(context, context.level.sounds.hit, point, 0.8f, 2500.0f);
        sparks(context.command, point, normal);
        context.level.effects.push_back({ .kind = Effect::Kind::Hit, .by = context.level.by, .from = point, .to = point, .normal = normal });
        damage(context, hitbox->target, hitbox->part, damage_to(hitbox->part) * strength, direction);
        return;
    }
    play(context, context.level.sounds.impact, point, 0.4f, 2000.0f);
    if (auto& body = context.sys.get<physics::RigidBody3D>(entity))
        body->apply_impulse(direction * 160.0f);
    else
        leave_mark(context.command, context.level, point, normal);
}

// The server's to say, as for the enemies.
std::optional<WeaponSystem::Mate> WeaponSystem::find_mate(Context& context, glm::vec3 from, glm::vec3 direction, float reach)
{
    std::optional<Mate> nearest;
    if (!context.level.simulates())
        return nearest;
    for (auto [entity, soldier, transform, stance, health] : context.sys.query<Soldier, ecs::Transform, Stance, Health>()) {
        if (entity == context.self || health.left <= 0.0f)
            continue;
        Past const then = as_seen(soldier.past, context.seen, { 0, transform.get_local_position(), stance });
        glm::vec3 const feet = then.position;
        auto const passes = pass_through(then.stance, feet, from, direction);
        if (!passes || glm::distance(from, feet + passes->point) > reach)
            continue;
        reach = glm::distance(from, feet + passes->point);
        nearest = Mate{ entity, feet + passes->point, passes->part };
    }
    return nearest;
}

void WeaponSystem::hit_mate(Context& context, Mate const& mate, float amount, glm::vec3 direction)
{
    play(context, context.level.sounds.hit, mate.point, 0.8f, 2500.0f);
    sparks(context.command, mate.point, -direction);
    context.level.effects.push_back({ .kind = Effect::Kind::Hit, .by = context.level.by, .from = mate.point, .to = mate.point, .normal = -direction });
    if (auto& health = context.sys.get<Health>(mate.entity))
        wound(context.sys, context.level, mate.entity, *health, amount, context.eye);
    if (context.soldier) {
        context.soldier->tell(Notice::Friend);
        ++context.soldier->hits;
    }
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
    // It knows where that came from.
    target->alarm = 6.0f;
    target->watched = context.eye;
    auto const play_once = [&animation](int clip) {
        animation->clip = clip;
        animation->time = 0.0f;
        animation->looping = false;
    };
    if (target->health > 0.0f) {
        if (part == BodyPart::Leg && !target->crippled) {
            target->crippled = true;
            play_once(enemy::kDeath);
        }
        return;
    }

    target->down = true;
    ++context.level.targets_down;
    // Crippled, it is already falling: TargetSystem lets go.
    if (!target->crippled)
        play_once(enemy::kDeath);
    if (context.soldier)
        context.soldier->tell(part == BodyPart::Head ? Notice::HeadShot : Notice::Down);
    // Nothing stops on it any more.
    if (auto& collider = context.sys.get<physics::Collider3D>(entity))
        collider->channels = 0;
    for (auto [part_entity, hitbox, collider] : context.sys.query<Hitbox, physics::Collider3D>())
        if (hitbox.target == entity)
            collider.channels = 0;
}

bool WeaponSystem::take_down(Context& context, bool asked)
{
    Level& level = context.level;
    context.soldier->can_take_down = false;
    std::optional<ecs::entity> found;
    for (auto [entity, target, transform] : context.sys.query<Target, ecs::Transform>()) {
        glm::vec3 const own = transform.get_local_position();
        glm::vec2 const way = glm::vec2(own - context.eye);
        float const distance = glm::length(way);
        glm::vec2 const look = glm::vec2(context.look);
        if (target.down || target.alarm > 0.0f || distance < 1.0f || distance > kTakeDownReach
            || glm::dot(way / distance, glm::normalize(look)) < 0.6f)
            continue;
        // From behind, or the side.
        glm::vec2 const forward(transform.get_local_rotation() * glm::vec3(0.0f, -1.0f, 0.0f));
        glm::vec3 const chest = own + glm::vec3(0.0f, 0.0f, 100.0f) - context.eye;
        if (glm::dot(way / distance, forward) < 0.0f || level.building.trace(context.eye, chest, glm::length(chest)))
            continue;
        found = entity;
    }
    context.soldier->can_take_down = found.has_value();
    if (!found || !asked)
        return false;
    damage(context, *found, BodyPart::Torso, 1000.0f, glm::normalize(glm::vec3(context.look.x, context.look.y, 0.0f)));
    context.soldier->can_take_down = false;
    context.soldier->tell(Notice::Silent);
    return true;
}

void WeaponSystem::strike(Context& context, Weapon& weapon)
{
    Level& level = context.level;
    weapon.swing = 1.0f;
    if (!level.simulates())
        return;
    auto wall = level.building.trace(context.eye, context.look, kStrikeReach);
    if (wall) {
        wall->block = level.building.board_beside(wall->block);
        wall->material = level.building.at(wall->block);
    }
    std::optional<physics::RayHit3D> other;
    if (auto world = context.sys.resource<physics::PhysicsWorld3D>(); world.is_valid())
        other = world->raycast(context.eye, context.look, wall ? wall->distance : kStrikeReach, channel::kHitbox | channel::kShot, true);
    if (auto const mate = find_mate(context, context.eye, context.look, other ? other->distance : wall ? wall->distance : kStrikeReach)) {
        level.effects.push_back({ .kind = Effect::Kind::Strike, .by = level.by, .from = context.eye, .to = mate->point, .normal = {} });
        hit_mate(context, *mate, kStrikeDamage, context.look);
        return;
    }
    if (!other && !wall)
        return;
    level.noises.push_back({ context.eye, 700.0f });
    glm::vec3 const struck = other ? other->point : wall->point;
    level.effects.push_back({ .kind = Effect::Kind::Strike, .by = level.by, .from = context.eye, .to = struck, .normal = {} });
    if (other) {
        ecs::entity const entity = context.sys.entity_from_index(other->id);
        if (auto& hitbox = context.sys.get<Hitbox>(entity)) {
            play(context, level.sounds.hit, other->point, 0.8f, 1500.0f);
            damage(context, hitbox->target, BodyPart::Torso, kStrikeDamage, context.look);
        } else {
            play(context, level.sounds.smash, other->point, 0.5f, 1500.0f);
            if (auto& body = context.sys.get<physics::RigidBody3D>(entity))
                body->apply_impulse(context.look * 500.0f);
        }
        return;
    }
    if (!breaks(wall->material)) {
        play(context, level.sounds.impact, wall->point, 0.8f, 1500.0f);
        leave_mark(context.command, level, wall->point, wall->normal);
        return;
    }
    play(context, level.sounds.smash, wall->point, 0.9f, 2000.0f);
    fly_off(context.command, level, level.building.smash(wall->block, wall->normal), context.look, 300.0f);
    collapse(context.command, level);
}

void WeaponSystem::place_charge(Context& context, Weapon& weapon)
{
    Level& level = context.level;
    if (weapon.charges <= 0) {
        context.soldier->tell(Notice::NoCharge);
        return;
    }
    auto wall = level.building.trace(context.eye, context.look, kChargeReach);
    if (wall) {
        wall->block = level.building.board_beside(wall->block);
        wall->material = level.building.at(wall->block);
    }
    // On a floor or under a ceiling, not on a table.
    bool const flat = wall && std::abs(wall->normal.z) > 0.5f;
    if (!wall || (flat && furniture(wall->material))) {
        context.soldier->tell(Notice::NoWall);
        return;
    }
    if (!blows_up(wall->material)) {
        context.soldier->tell(wall->material == Material::Hard ? Notice::Armored : Notice::TooHard);
        return;
    }
    --weapon.charges;
    ecs::Transform transform = at(wall->point + wall->normal * 2.0f - glm::vec3(0.0f, 0.0f, !flat ? 12.0f : wall->normal.z < 0.0f ? 5.0f : 0.0f));
    ecs::GlobalTransform global = placed(transform);
    Charge charge;
    charge.block = wall->block;
    charge.normal = wall->normal;
    charge.by = context.self;
    context.command.create_entity(std::move(global), std::move(transform),
        charge_look(wall->normal), std::move(charge), net::Replicated{}, LevelPiece{});
}

void WeaponSystem::blow_charges(Accessor& sys, ecs::Command& command, Level& level, float dt)
{
    for (auto [entity, charge] : sys.query<Charge>()) {
        charge.left -= dt;
        if (charge.left > 0.0f)
            continue;
        command.delete_entity(entity);
        glm::vec3 const center = block_center(charge.block);
        Context context{ sys, command, level, center, -charge.normal, nullptr, charge.by };
        if (sys.is_entity_valid(charge.by))
            if (auto& soldier = sys.get<Soldier>(charge.by))
                context.soldier = &*soldier;
        fly_off(command, level, level.building.breach(charge.block, charge.normal), -charge.normal, 650.0f);
        collapse(command, level);
        level.effects.push_back({ .kind = Effect::Kind::Blast, .by = 0, .from = center, .to = center, .normal = charge.normal });
        level.noises.push_back({ center, 2500.0f });
        flash(context.command, center + charge.normal * 40.0f, 1200.0f, 0.12f);
        play(context, level.sounds.breach, center, 1.0f, 8000.0f);

        float const floor = static_cast<float>(charge.block.z / kStorey) * kStoreyHeight;
        // Not through the walls still there.
        auto const reached = [&](glm::vec3 feet, float height) {
            glm::vec3 const chest = feet + glm::vec3(0.0f, 0.0f, height) - center;
            // Through a floor: those over it and those under.
            if (std::abs(charge.normal.z) > 0.5f)
                return glm::length(chest) < kBlast * 1.2f && !level.building.trace(center, chest, glm::length(chest));
            return glm::length(feet - glm::vec3(center.x, center.y, floor)) < kBlast && !level.building.trace(center, chest, glm::length(chest));
        };
        // Whoever placed it had it in hand, and knows: only the others.
        for (auto [mate, soldier, transform, stance, health] : sys.query<Soldier, ecs::Transform, Stance, Health>())
            if (mate != charge.by && health.left > 0.0f && reached(transform.get_local_position(), chest_height(stance)))
                hit_mate(context, { mate, transform.get_local_position() + glm::vec3(0.0f, 0.0f, chest_height(stance)), BodyPart::Torso }, 100.0f, -charge.normal);
        std::vector<std::pair<ecs::entity, glm::vec3>> caught;
        for (auto [target_entity, target, transform] : context.sys.query<Target, ecs::Transform>()) {
            glm::vec3 const away = transform.get_local_position() - glm::vec3(center.x, center.y, floor);
            if (!target.down && reached(transform.get_local_position(), 80.0f))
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
    if (!context.here)
        return;
    // Its barrel doesn't go into the walls.
    constexpr float kLength = 90.0f;
    auto const wall = context.level.building.trace(context.eye, context.look, kLength);
    weapon.tucked = toward(weapon.tucked, wall ? 1.0f - wall->distance / kLength : 0.0f, dt / 0.12f);

    glm::vec2 velocity{ 0.0f };
    bool grounded = true;
    if (auto& body = context.sys.get<physics::RigidBody3D>(context.self)) {
        velocity = body->linear_velocity;
        grounded = body->grounded;
    }
    float const speed = grounded ? glm::length(velocity) : 0.0f;
    weapon.run = toward(weapon.run, speed > kSprinting ? 1.0f : 0.0f, dt / 0.18f);
    // In step with the feet: two steps a cycle.
    weapon.stride = std::fmod(weapon.stride + dt * (1.6f + speed * 0.02f), 2.0f * std::numbers::pi_v<float>);
    float const run = glm::smoothstep(0.0f, 1.0f, weapon.run);

    // It follows, late: the way one goes, and where one looks.
    float const yaw = input.axes[controls::kYawAxis];
    glm::vec2 const looked{ yaw, glm::radians(input.axes[controls::kPitchAxis]) };
    glm::vec2 turned = looked - weapon.looked;
    turned.x = std::remainder(turned.x, 2.0f * std::numbers::pi_v<float>);
    weapon.looked = looked;
    glm::vec2 const ahead{ std::cos(yaw), std::sin(yaw) };
    glm::vec2 const drift = glm::vec2(glm::dot(velocity, glm::vec2(-ahead.y, ahead.x)), glm::dot(velocity, ahead)) / 330.0f;
    weapon.drift += (glm::clamp(drift, -1.5f, 1.5f) - weapon.drift) * (1.0f - std::exp(-dt / 0.09f));
    weapon.lag += (glm::clamp(turned / dt, -6.0f, 6.0f) - weapon.lag) * (1.0f - std::exp(-dt / 0.07f));

    // Out of the way and turned for as long as the magazine takes, which goes in with a push.
    float const loaded = weapon.reloading > 0.0f ? 1.0f - weapon.reloading / gun_of(weapon).reload : 0.0f;
    float const reload = glm::smoothstep(0.0f, 0.18f, loaded) * (1.0f - glm::smoothstep(0.8f, 1.0f, loaded));
    float const push = std::sin(std::numbers::pi_v<float> * std::clamp((loaded - 0.6f) / 0.14f, 0.0f, 1.0f));
    float const aim = glm::smoothstep(0.0f, 1.0f, weapon.aim);
    // Down the sights, nothing moves it off the middle of the screen.
    float const loose = 1.0f - aim;
    // On its way there it dips, and rolls into the shoulder.
    float const raising = std::sin(std::numbers::pi_v<float> * weapon.aim);
    glm::vec3 position = glm::mix(glm::vec3{ 11.0f, -34.0f, -9.0f }, glm::vec3{ 0.0f, -13.0f, 0.0f }, aim);
    position += glm::vec3{ 0.0f, weapon.kick * 1.8f + weapon.tucked * 34.0f, -reload * 4.0f + push * 2.0f - weapon.tucked * 8.0f };
    position += glm::vec3{ 0.0f, 2.0f, -1.6f } * raising;
    position += glm::vec3{ -1.1f * weapon.drift.x - 0.5f * weapon.lag.x, 1.4f * weapon.drift.y, 0.4f * weapon.lag.y - 0.5f * std::abs(weapon.drift.y) } * loose;
    // The blow: forward, across.
    float const blow = std::sin(std::numbers::pi_v<float> * weapon.swing);
    position += glm::vec3{ -10.0f, -24.0f, 4.0f } * blow;
    // Breathing moves it a little, walking more, sprinting a lot, across the chest.
    float const sway = (0.12f + std::min(speed / 480.0f, 1.0f) * 0.7f + run * 2.4f) * loose;
    position += glm::vec3{ std::sin(weapon.stride), 0.0f, -0.7f * std::abs(std::cos(weapon.stride)) } * sway;
    position += glm::vec3{ 3.0f, 0.0f, -3.0f } * run;
    position.z -= weapon.drawing * 22.0f;
    // Muzzle down while reloading or against a wall, up with each shot.
    float const down = reload * 0.35f - push * 0.12f + weapon.tucked * 0.9f - weapon.kick * 0.02f * loose
        + run * 0.12f + weapon.drawing * 0.7f + (0.02f * weapon.drift.y + 0.015f * weapon.lag.y) * loose;
    float const across = blow * 0.9f - run * (0.65f + 0.08f * std::sin(weapon.stride));
    float const rolled = raising * 0.12f - reload * 0.45f + weapon.drift.x * 0.06f * loose;
    for (auto [entity, model, transform] : context.sys.query<WeaponModel, ecs::Transform>()) {
        transform.set_local_position(position);
        transform.set_local_rotation(glm::angleAxis(across, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::angleAxis(down, glm::vec3(1.0f, 0.0f, 0.0f)) * glm::angleAxis(rolled, glm::vec3(0.0f, 1.0f, 0.0f)));
    }
}

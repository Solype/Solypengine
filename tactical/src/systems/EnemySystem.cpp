#include "EnemySystem.hpp"
#include "Effects.hpp"
#include "GameSystem.hpp"
#include "Net.hpp"
#include "TargetSystem.hpp"
#include "WeaponSystem.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

using namespace tactical;

namespace {

constexpr float kSight = 2200.0f;
// Cosine of how far to each side it sees: 60 degrees, 90 once on its guard.
constexpr float kCalmView = 0.5f;
constexpr float kAlarmedView = 0.0f;
constexpr float kAlarm = 6.0f;
// From the moment it sees somebody to its first bullet. Longer from far away.
constexpr float kReaction = 0.55f;
constexpr float kReactionFar = 0.5f;
// What it takes to notice somebody when nothing happened yet: more from far
// away, twice as much if they are crouched.
constexpr float kNotice = 0.25f;
constexpr float kNoticeFar = 1.2f;
constexpr float kShotInterval = 0.4f;
constexpr float kDamage = 14.0f;
// Half of how far its bullets go aside, for each unit of distance.
constexpr float kSpread = 0.055f;
constexpr float kTurnSpeed = 4.0f;
constexpr float kRaiseTime = 0.3f;

}

void EnemySystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(simulates).after<WeaponSystem>().before<TargetSystem>().before<GameSystem>();
}

void EnemySystem::execute(float dt, Accessor sys, ecs::Command& command)
{
    if (dt <= 0.0f)
        return;
    auto locked = sys.resource<Level>().operator->();
    Level& level = *locked.operator->();
    std::vector<Noise> const noises = std::exchange(level.noises, {});
    std::vector<Prey> preys;
    for (auto [entity, soldier, health, stance, transform] : sys.query<Soldier, Health, Stance, ecs::Transform>()) {
        soldier.stealth = Soldier::Stealth::Hidden;
        if (health.left > 0.0f)
            preys.push_back({ entity, soldier, health, stance, transform.get_local_position() });
    }
    bool alarmed = false;

    for (auto [entity, target, transform] : sys.query<Target, ecs::Transform>()) {
        if (target.down) {
            target.raised = std::max(target.raised - dt / kRaiseTime, 0.0f);
        } else {
            glm::vec3 const own = transform.get_local_position();
            glm::vec3 const eye = own + glm::vec3(0.0f, 0.0f, target.crippled ? 105.0f : 125.0f);
            glm::vec3 const forward = transform.get_local_rotation() * glm::vec3(0.0f, -1.0f, 0.0f);

            // Hears: goes to look that way.
            for (Noise const& noise : noises)
                if (glm::distance(noise.at, own) < noise.reach) {
                    target.alarm = kAlarm;
                    target.watched = noise.at;
                }

            // Sees the nearest one it can: its head or its chest, with nothing
            // in between.
            Prey const *prey = nullptr;
            glm::vec3 aimed{ 0.0f };
            float distance = kSight;
            for (Prey const& other : preys) {
                glm::vec2 const way(other.feet - own);
                float const away = glm::length(way);
                if (away <= 1.0f || away >= distance
                    || glm::dot(way / away, glm::vec2(forward)) <= (target.alarm > 0.0f ? kAlarmedView : kCalmView))
                    continue;
                auto world = sys.resource<physics::PhysicsWorld3D>();
                for (glm::vec3 const part : { glm::vec3(0.0f, 0.0f, chest_height(other.stance)), eyes_of(other.stance) }) {
                    glm::vec3 const to = other.feet + part - eye;
                    float const length = glm::length(to);
                    if (!level.building.trace(eye, to, length)
                        && !(world.is_valid() && world->raycast(eye, to, length, channel::kShot, true))) {
                        prey = &other;
                        aimed = part;
                        distance = away;
                        break;
                    }
                }
            }
            bool seen = prey != nullptr;
            if (seen && target.alarm <= 0.0f) {
                target.noticed += dt / ((kNotice + kNoticeFar * distance / kSight) * (1.0f + prey->stance.crouch));
                seen = target.noticed >= 1.0f;
            } else {
                target.noticed = std::max(target.noticed - dt, 0.0f);
            }
            if (seen) {
                target.alarm = kAlarm;
                target.watched = prey->feet;
                target.seen += dt;
                prey->soldier.stealth = Soldier::Stealth::Seen;
            } else {
                // Out of its sight a moment: it doesn't start all over.
                target.seen = std::max(target.seen - dt * 0.5f, 0.0f);
                target.alarm = std::max(target.alarm - dt, 0.0f);
            }

            alarmed = alarmed || target.alarm > 0.0f;

            float off = 0.0f;
            auto const turn_by = [&](float angle, float speed) {
                if (std::abs(angle) > 0.01f)
                    transform.set_local_rotation(glm::angleAxis(std::clamp(angle, -speed * dt, speed * dt), glm::vec3(0.0f, 0.0f, 1.0f))
                        * transform.get_local_rotation());
            };
            if (target.alarm > 0.0f) {
                glm::vec2 const look(target.watched - own);
                if (glm::length(look) > 1.0f) {
                    off = std::remainder(std::atan2(look.y, look.x) - std::atan2(forward.y, forward.x), 2.0f * std::numbers::pi_v<float>);
                    turn_by(off, kTurnSpeed);
                }
            } else if (target.scan > 0.0f) {
                // Looks around, a moment each way.
                target.until_turn -= dt;
                if (target.until_turn <= 0.0f) {
                    target.until_turn = random_between(2.5f, 5.0f);
                    target.heading = random_between(-target.scan, target.scan);
                }
                // Its forward at no turn: -y.
                float const now = std::atan2(forward.y, forward.x) + std::numbers::pi_v<float> / 2.0f;
                turn_by(std::remainder(target.home + target.heading - now, 2.0f * std::numbers::pi_v<float>), 1.2f);
            }
            target.raised = std::clamp(target.raised + (target.alarm > 0.0f ? dt : -dt) / kRaiseTime, 0.0f, 1.0f);

            // A hit makes it lose its aim.
            target.cooldown = std::max(target.cooldown - dt, target.flinch);
            float const reaction = kReaction + kReactionFar * distance / kSight;
            if (seen && target.seen > reaction && target.cooldown <= 0.0f && target.raised >= 1.0f && std::abs(off) < 0.15f) {
                target.cooldown = kShotInterval * random_between(0.8f, 1.3f);
                shoot(sys, command, level, own + glm::vec3(glm::normalize(glm::vec2(prey->feet - own)) * 60.0f, target.crippled ? 85.0f : 100.0f), *prey, aimed);
            }
        }
    }
    if (alarmed)
        for (Prey const& prey : preys)
            if (prey.soldier.stealth == Soldier::Stealth::Hidden)
                prey.soldier.stealth = Soldier::Stealth::Searched;
}

void EnemySystem::shoot(Accessor& sys, ecs::Command& command, Level& level, glm::vec3 muzzle, Prey const& prey, glm::vec3 aimed)
{
    glm::vec3 const feet = prey.feet;
    Stance const& stance = prey.stance;
    glm::vec3 const direction = glm::normalize(
        glm::normalize(feet + aimed - muzzle) + random_in_cube(kSpread));
    play_at(sys, level, level.sounds.shot, muzzle, 0.9f, 5000.0f);
    flash(command, muzzle, 400.0f, 0.05f);

    // Where it passes the player: their capsule, seen from the side.
    float const flat = glm::length(glm::vec2(direction));
    float const reach = glm::distance(glm::vec2(muzzle), glm::vec2(feet)) / std::max(flat, 0.01f);
    glm::vec3 const passes = muzzle + direction * reach - feet;
    // Leaning, its top is to the side.
    float const height = body_height(stance);
    glm::vec2 const middle = stance.leaned * glm::smoothstep(0.4f * height, 0.85f * height, passes.z);
    bool const on_player = glm::length(glm::vec2(passes) - middle) < kPlayerRadius && passes.z > 0.0f && passes.z < height;

    float length = on_player ? reach : kSight * 2.0f;
    auto const wall = level.building.trace(muzzle, direction, length);
    if (wall)
        length = wall->distance;
    std::optional<physics::RayHit3D> other;
    if (auto world = sys.resource<physics::PhysicsWorld3D>(); world.is_valid())
        other = world->raycast(muzzle, direction, length, channel::kShot, true);
    if (other)
        length = other->distance;
    tracer(command, muzzle, direction, length);
    Effect shown{ .kind = Effect::Kind::RobotShot, .by = 0, .from = muzzle, .to = muzzle + direction * length };

    if (other) {
        play_at(sys, level, level.sounds.impact, other->point, 0.4f, 2000.0f);
        leave_mark(command, other->point, other->normal);
        shown.normal = other->normal;
    } else if (wall) {
        play_at(sys, level, level.sounds.impact, wall->point, 0.5f, 2500.0f);
        if (!break_block(command, level, wall->block, direction)) {
            leave_mark(command, wall->point, wall->normal);
            shown.normal = wall->normal;
        }
    } else if (on_player) {
        prey.health.left = std::max(prey.health.left - kDamage, 0.0f);
        prey.health.hurt = 1.0f;
        if (auto sounds = sys.resource<audio::SoundQueue>(); sounds.is_valid() && prey.entity == level.player)
            sounds->play(level.sounds.hurt, { .volume = 0.8f, .pitch = random_between(0.95f, 1.05f) });
    }
    level.effects.push_back(shown);
}

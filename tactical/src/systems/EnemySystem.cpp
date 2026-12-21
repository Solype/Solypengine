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
constexpr float kWalkSpeed = 110.0f;
constexpr float kRunSpeed = 320.0f;
// It stops running there, not to come upon somebody too fast.
constexpr float kCareful = 450.0f;
// How many come at once; the others wait where they are, turned that way.
constexpr int kHunters = 3;
// How far a stroll takes it.
constexpr float kStroll = 2500.0f;
// Between two of them, and from a player.
constexpr float kApart = 80.0f;
constexpr float kFromPlayer = 70.0f;
constexpr float kEyes = 160.0f;
constexpr float kEyesCrippled = 120.0f;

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
    Around around;
    std::vector<Prey>& preys = around.preys;
    for (auto [entity, soldier, health, stance, transform] : sys.query<Soldier, Health, Stance, ecs::Transform>()) {
        soldier.stealth = Soldier::Stealth::Hidden;
        if (health.left > 0.0f)
            preys.push_back({ entity, soldier, health, stance, transform.get_local_position() });
    }
    bool alarmed = false;
    for (auto [entity, crate, transform] : sys.query<Crate, ecs::Transform>())
        around.crates.emplace_back(transform.get_local_position());
    for (auto [entity, target, transform] : sys.query<Target, ecs::Transform>())
        if (!target.down) {
            around.robots.emplace_back(transform.get_local_position());
            around.hunting += target.hunts;
        }

    for (auto [entity, target, transform, animation] : sys.query<Target, ecs::Transform, components3d::SkeletalAnimation>()) {
        if (target.down) {
            target.raised = std::max(target.raised - dt / kRaiseTime, 0.0f);
        } else {
            glm::vec3 const own = transform.get_local_position();
            glm::vec3 const eye = own + glm::vec3(0.0f, 0.0f, target.crippled ? kEyesCrippled : kEyes);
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
            decide(level, target, own, seen, around, dt);
            float const speed = walk(sys, level, target, transform, around, dt);
            // WeaponSystem's, once it is crippled.
            int const clip = speed > 200.0f ? enemy::kRun : speed > 0.0f ? enemy::kWalk : target.alarm > 0.0f ? enemy::kGuard : enemy::kIdle;
            if (!target.crippled && animation.clip != clip) {
                animation.clip = clip;
                animation.time = 0.0f;
                animation.looping = true;
            }

            float off = 0.0f;
            auto const turn_by = [&](float angle, float speed) {
                if (std::abs(angle) > 0.01f)
                    transform.set_local_rotation(glm::angleAxis(std::clamp(angle, -speed * dt, speed * dt), glm::vec3(0.0f, 0.0f, 1.0f))
                        * transform.get_local_rotation());
            };
            glm::vec2 look(target.watched - own);
            if (!seen && !target.path.empty())
                look = target.path.back() - glm::vec2(own);
            // Where it came to look, it looks around.
            bool const there = target.hunts && target.path.empty() && !seen && glm::length(look) < 150.0f;
            if ((target.alarm > 0.0f || !target.path.empty()) && !there) {
                if (glm::length(look) > 1.0f) {
                    off = std::remainder(std::atan2(look.y, look.x) - std::atan2(forward.y, forward.x), 2.0f * std::numbers::pi_v<float>);
                    turn_by(off, kTurnSpeed);
                    // Where it will look around from, once there.
                    if (!target.stays)
                        target.home = std::atan2(look.y, look.x) + std::numbers::pi_v<float> / 2.0f;
                }
            } else if (target.scan > 0.0f) {
                // Looks around, a moment each way.
                target.until_turn -= dt;
                if (target.until_turn <= 0.0f) {
                    target.until_turn = there ? random_between(0.7f, 1.4f) : random_between(2.5f, 5.0f);
                    float const most = there ? 2.4f : target.scan;
                    target.heading = random_between(-most, most);
                }
                // Its forward at no turn: -y.
                float const now = std::atan2(forward.y, forward.x) + std::numbers::pi_v<float> / 2.0f;
                turn_by(std::remainder(target.home + target.heading - now, 2.0f * std::numbers::pi_v<float>), there ? 3.0f : 1.2f);
            }
            target.raised = std::clamp(target.raised + (target.alarm > 0.0f ? dt : -dt) / kRaiseTime, 0.0f, 1.0f);

            // A hit makes it lose its aim.
            target.cooldown = std::max(target.cooldown - dt, target.flinch);
            float const reaction = kReaction + kReactionFar * distance / kSight;
            if (seen && target.seen > reaction && target.cooldown <= 0.0f && target.raised >= 1.0f && std::abs(off) < 0.15f) {
                target.cooldown = kShotInterval * random_between(0.8f, 1.3f);
                shoot(sys, command, level, own + glm::vec3(glm::normalize(glm::vec2(prey->feet - own)) * 60.0f, target.crippled ? 105.0f : 135.0f), *prey, aimed);
            }
        }
    }
    if (alarmed)
        for (Prey const& prey : preys)
            if (prey.soldier.stealth == Soldier::Stealth::Hidden)
                prey.soldier.stealth = Soldier::Stealth::Searched;
}

void EnemySystem::decide(Level const& level, Target& target, glm::vec2 own, bool seen, Around& around, float dt)
{
    target.rest = std::max(target.rest - dt, 0.0f);
    auto const go = [&](glm::vec2 to) {
        around.searched = true;
        target.goal = to;
        target.path = level.building.path(own, to, around.crates);
        float length = 0.0f;
        glm::vec2 from = own;
        for (auto point = target.path.rbegin(); point != target.path.rend(); from = *point++)
            length += glm::distance(from, *point);
        target.trip = 4.0f + 2.0f * length / kWalkSpeed;
    };
    if (target.stays || target.crippled || seen) {
        target.path.clear();
        target.hunts = target.hunts && seen;
        // Lost, it waits a moment before it comes.
        target.rest = std::max(target.rest, 0.8f);
        return;
    }
    if (target.alarm > 0.0f) {
        // Startled: it stops, then goes and sees.
        if (!target.hunts && !target.path.empty()) {
            target.path.clear();
            target.rest = random_between(0.4f, 1.0f);
        }
        glm::vec2 const watched(target.watched);
        bool const moved = glm::distance(watched, target.goal) > 150.0f;
        if (target.rest <= 0.0f && !around.searched && (target.hunts ? moved : around.hunting < kHunters)) {
            around.hunting += !target.hunts;
            target.hunts = true;
            target.rest = 1.0f;
            go(watched);
        }
        // It doesn't forget on the way.
        if (!target.path.empty())
            target.alarm = std::max(target.alarm, kAlarm * 0.6f);
    } else {
        if (std::exchange(target.hunts, false))
            target.rest = random_between(1.0f, 3.0f);
        if (!target.path.empty() || target.rest > 0.0f || around.searched || level.building.rooms().empty())
            return;
        // Anywhere in a room not too far.
        target.rest = 0.5f;
        auto const& rooms = level.building.rooms();
        Building::Room const& room = rooms[static_cast<std::size_t>(random_between(0.0f, static_cast<float>(rooms.size()) - 0.01f))];
        glm::vec2 const low(room.low * kCell);
        glm::vec2 const high(room.high * kCell);
        glm::ivec2 const block(random_between(low.x, high.x), random_between(low.y, high.y));
        glm::vec2 const there(on_floor(block));
        if (!level.building.walkable(block) || glm::distance(there, own) > kStroll)
            return;
        target.scan = 1.2f;
        go(there);
    }
}

float EnemySystem::walk(Accessor& sys, Level const& level, Target& target, ecs::Transform& transform, Around const& around, float dt)
{
    glm::vec3 const position = transform.get_local_position();
    glm::vec2 const own(position);
    while (!target.path.empty() && glm::distance(target.path.back(), own) < 5.0f)
        target.path.pop_back();
    target.trip -= dt;
    auto const stop = [&target](float rest) {
        target.path.clear();
        target.rest = std::max(target.rest, rest);
        return 0.0f;
    };
    if (target.path.empty())
        return 0.0f;
    if (target.trip <= 0.0f)
        return stop(1.0f);

    glm::vec2 const way = target.path.back() - own;
    float const left = glm::length(way);
    glm::vec2 const ahead = way / left;
    glm::vec2 const forward(transform.get_local_rotation() * glm::vec3(0.0f, -1.0f, 0.0f));
    float speed = target.hunts && glm::distance(own, target.goal) > kCareful ? kRunSpeed : kWalkSpeed;
    // It turns first.
    if (glm::dot(forward, ahead) < 0.5f)
        speed = 0.0f;
    glm::vec2 const step = ahead * std::min(speed * dt, left);
    glm::vec2 aside(0.0f);
    for (glm::vec2 const other : around.robots) {
        glm::vec2 const away = own - other;
        float const distance = glm::length(away);
        if (distance < 0.1f || distance > kApart)
            continue;
        // Somebody is already there.
        if (target.path.size() == 1 && glm::distance(other, target.path.back()) < kApart)
            return stop(random_between(2.0f, 5.0f));
        // Each to its right, or they'd stay face to face.
        glm::vec2 const back = away / distance;
        aside += (back + glm::vec2(-back.y, back.x)) * (1.0f - distance / kApart) * kWalkSpeed * dt;
    }
    for (Prey const& prey : around.preys)
        if (glm::vec2 const to = glm::vec2(prey.feet) - own; glm::length(to) < kFromPlayer && glm::dot(to, ahead) > 0.0f)
            return 0.0f;
    if (auto const world = sys.resource<physics::PhysicsWorld3D>(); speed > 0.0f && world.is_valid()
        && world->raycast(position + glm::vec3(0.0f, 0.0f, 40.0f), glm::vec3(ahead, 0.0f), 55.0f, channel::kShot, true))
        return stop(0.5f);
    // Never faster for it.
    glm::vec2 around_them = step + aside;
    if (float const length = glm::length(around_them), most = std::max(speed, kWalkSpeed) * dt; length > most)
        around_them *= most / length;
    // Off its way for one of the others, or as it was, or along the wall; from
    // a bad place, anywhere.
    bool const stuck = !level.building.walkable(block_under(own));
    for (glm::vec2 const to : { own + around_them, own + step, own + glm::vec2(step.x, 0.0f), own + glm::vec2(0.0f, step.y) })
        if (stuck || level.building.walkable(block_under(to))) {
            transform.set_local_position({ to, position.z });
            return speed;
        }
    return stop(0.5f);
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

#pragma once

#include "Building.hpp"
#include "Style.hpp"
#include "ecs/Declare.hpp"
#include "ecs/Entity.hpp"
#include <cstdint>
#include <deque>
#include <glm/glm.hpp>
#include <vector>

namespace tactical {

// physics::Collider3D::channels: two colliders meet if they share one.
namespace channel {
inline constexpr std::uint32_t kSolid = 1u << 0;  // stops people and crates
inline constexpr std::uint32_t kDebris = 1u << 1; // stops debris
inline constexpr std::uint32_t kShot = 1u << 2;   // stops bullets (walls aside: Building::trace)
inline constexpr std::uint32_t kHitbox = 1u << 3; // a part of somebody, for bullets
}

// A lamp, lit only for who is on its storey: light goes through floors.
COMPONENT(Lamp) {
    // The block it hangs from: they fall together.
    glm::ivec3 held{ 0 };
    float floor = 0.0f;
    float intensity = 0.0f;
    float range = 0.0f;
};

// Goes away with the building, see build_level.
COMPONENT(LevelPiece) {
};

// All the lines of the players' hitboxes shown, in its CuboidChunk
// (HitboxSystem).
COMPONENT(HitboxWire) {
};

// Gone when it runs out.
COMPONENT(Lifetime) {
    FIELD(float, left, 1.0f)
};

// Of a bullet, on a block of the building (none: z < 0): goes with it.
COMPONENT(Mark) {
    glm::ivec3 block{ 0, 0, -1 };
};

COMPONENT(Weapon) {
    // What it was given, see equip().
    Loadout loadout;
    // In hand: 0 for the primary, 1 for the secondary.
    READ_ONLY_FIELD(int, slot, 0)
    FIELD(int, ammo, kGuns[kPrimaries[0]].magazine)
    // In the other one.
    FIELD(int, spare, kGuns[kSecondaries[0]].magazine)
    FIELD(int, charges, kKits[0].charges)
    // Taking the other one: 1 at its start, then down to 0.
    READ_ONLY_FIELD(float, drawing, 0.0f)
    READ_ONLY_FIELD(float, cooldown, 0.0f)
    // Seconds left. 0: not reloading.
    READ_ONLY_FIELD(float, reloading, 0.0f)
    // 0: at the hip, 1: down the sights.
    READ_ONLY_FIELD(float, aim, 0.0f)
    // How far the last shots pushed it back.
    READ_ONLY_FIELD(float, kick, 0.0f)
    // Pulled back for what is right in front, 0 to 1.
    READ_ONLY_FIELD(float, tucked, 0.0f)
    // A blow with it: 1 at its start, then down to 0.
    READ_ONLY_FIELD(float, swing, 0.0f)
    // Sprinting, 0 to 1, and where in a stride, radians.
    READ_ONLY_FIELD(float, run, 0.0f)
    float stride = 0.0f;
    // How it follows its player, late: to the right and ahead, of a run's speed;
    // turning to the right and down, radians a second. And where it looked.
    glm::vec2 drift{ 0.0f };
    glm::vec2 lag{ 0.0f };
    glm::vec2 looked{ 0.0f };
};
inline Gun const& gun_of(Weapon const& weapon) { return kGuns[gun_in(weapon.loadout, weapon.slot)]; }
inline void swap(Weapon& weapon)
{
    weapon.slot = 1 - weapon.slot;
    std::swap(weapon.ammo, weapon.spare);
    weapon.reloading = weapon.cooldown = 0.0f;
}

// A player's: 0 standing, 1 crouched.
COMPONENT(Stance) {
    READ_ONLY_FIELD(float, crouch, 0.0f)
    // -1 to the left, 1 to the right, and how far that moves the head.
    READ_ONLY_FIELD(float, lean, 0.0f)
    glm::vec2 leaned{ 0.0f };
    // Where it faces, on the ground.
    glm::vec2 ahead{ 0.0f };
    // Degrees down where it looks, as input::PlayerInput has it.
    float pitch = 0.0f;
    // As Weapon::aim: its arms and head are elsewhere.
    float aim = 0.0f;
    bool grounded = true;
    // Climbing over something: 1 at its start, then down to 0. From where to
    // where, and how high in between.
    READ_ONLY_FIELD(float, climb, 0.0f)
    glm::vec3 climb_from{ 0.0f };
    glm::vec3 climb_to{ 0.0f };
    float climb_height = 0.0f;
};
// Faster than that, it sprints: whatever the gun, and never without the key.
inline constexpr float kSprinting = 390.0f;
inline float eye_height(Stance const& stance) { return glm::mix(165.0f, 92.0f, stance.crouch); }
// Leaning turns what is above the hips: the head goes to the side, and down.
inline constexpr float kLeanAngle = 0.61f; // radians, about 35 degrees
inline float hip_height(Stance const& stance) { return glm::mix(95.0f, 45.0f, stance.crouch); }
// How far to the side the head may go.
inline float lean_reach(Stance const& stance) { return (eye_height(stance) - hip_height(stance)) * glm::sin(kLeanAngle); }
// Of the eyes, from the feet.
inline glm::vec3 eyes_of(Stance const& stance)
{
    float const hips = hip_height(stance);
    return { stance.leaned, hips + (eye_height(stance) - hips) * glm::cos(stance.lean * kLeanAngle) };
}
inline float chest_height(Stance const& stance) { return glm::mix(115.0f, 60.0f, stance.crouch); }
inline float body_height(Stance const& stance) { return glm::mix(180.0f, 108.0f, stance.crouch); }

// What a player is told under the crosshair. As sent: add at the end.
enum class Notice : std::uint8_t { None, HeadShot, Down, Silent, NoCharge, NoWall, Armored, TooHard, Friend };

// What the others must know of a player, as sent to them at every tick; and
// to its own, who corrects what it predicted (NetReceiveSystem).
struct SoldierState {
    std::uint32_t round = 0;
    // Its last input taken into account: the rest is as of then.
    std::uint32_t input_tick = 0;
    glm::vec3 position{ 0.0f };
    float yaw = 0.0f;
    float pitch = 0.0f;
    float crouch = 0.0f;
    float lean = 0.0f;
    float health = 100.0f;
    std::uint8_t ammo = 0;
    std::uint8_t spare = 0;
    std::uint8_t slot = 0;
    std::uint8_t charges = 0;
    std::uint8_t pace = 0; // 0 still, 1 walking, 2 running, 3 sprinting
    // Which way, from where it faces: eighths of a turn to the right.
    std::uint8_t way = 0;
    float aim = 0.0f;
    bool reloading = false;
    bool in_the_air = false;
    std::uint8_t stealth = 0;
    bool can_take_down = false;
    Notice notice = Notice::None;
    std::uint8_t notices = 0;
    std::uint8_t hits = 0;
    // Where what last hurt it came from.
    glm::vec3 hurt_from{ 0.0f };
    Style style;
};

// A player's stance as the others know it, from what is sent of it: the
// same as its own (SoldierSystem), the lean already held back by the walls.
inline Stance stance_of(SoldierState const& state)
{
    Stance stance;
    stance.crouch = state.crouch;
    stance.lean = state.lean;
    stance.pitch = state.pitch;
    stance.aim = state.aim;
    stance.ahead = { std::cos(state.yaw), std::sin(state.yaw) };
    glm::vec2 const right{ -stance.ahead.y, stance.ahead.x };
    stance.leaned = right * ((eye_height(stance) - hip_height(stance)) * std::sin(stance.lean * kLeanAngle));
    return stance;
}

// A player, whoever it is played by (net::Owner).
struct Moved {
    std::uint32_t round = 0;
    std::uint32_t tick = 0;
    glm::vec3 position{ 0.0f };
    // The server's tick on its screen then: where it saw the others.
    double seen = 0.0;
};
// A player as sent at one of the server's ticks.
struct Past {
    std::uint32_t tick = 0;
    glm::vec3 position{ 0.0f };
    Stance stance;
};

COMPONENT(Soldier) {
    // What the robots know of it.
    enum class Stealth { Hidden, Searched, Seen };
    ENUM_FIELD(Stealth, stealth, Stealth::Hidden, "Hidden", "Searched", "Seen")
    // A robot is close enough, and doesn't know.
    READ_ONLY_FIELD(bool, can_take_down, false)
    // A window or something low is right in front.
    READ_ONLY_FIELD(bool, can_climb, false)
    // The last one, and how many there were.
    Notice notice = Notice::None;
    std::uint8_t notices = 0;
    // Robots or players it hit, counted round.
    std::uint8_t hits = 0;
    SoldierState state;
    // Server: where its player says it was, after each of its last inputs.
    std::deque<Moved> moves;
    // Server: its last ticks, oldest first, to judge a shot on what the one who
    // shoots saw. A quarter of a second: past it, the slow link is the
    // shooter's to bear, not the target's.
    static constexpr std::size_t kPast = 16;
    std::deque<Past> past;

    void tell(Notice what) { notice = what; ++notices; }
};

// What shows a player to the others. Its weapon: HeldWeapon.
COMPONENT(SoldierBody) {
    ecs::entity soldier{ 0, 0 };
    // What it had, to see it shoot and take the other gun.
    std::uint8_t ammo = 0;
    std::uint8_t slot = 0;
    // From 1 at a shot, or a change of gun, down to 0.
    float kick = 0.0f;
    float drawing = 0.0f;
    // Seconds off the ground: a stair isn't a jump.
    float in_the_air = 0.0f;
};

// One pushes it around.
COMPONENT(Crate) {
};

// What everybody plays, sent to the clients: an entity of its own.
COMPONENT(Mission) {
    // Client: its server plays another version of the game.
    bool other_version = false;
    // Another one at each building, the same one started again included.
    READ_ONLY_FIELD(std::uint32_t, round, 0u)
    READ_ONLY_FIELD(std::uint32_t, seed, 0u)
    READ_ONLY_FIELD(float, time, 0.0f)
    READ_ONLY_FIELD(int, targets, 0)
    READ_ONLY_FIELD(int, targets_down, 0)
    READ_ONLY_FIELD(int, shots, 0)
    READ_ONLY_FIELD(int, shots_hit, 0)
    READ_ONLY_FIELD(bool, lost, false)
};

// A player's.
COMPONENT(Health) {
    FIELD(float, left, 100.0f)
    // 1 when just hit, then down to 0.
    READ_ONLY_FIELD(float, hurt, 0.0f)
    // Where that came from.
    glm::vec3 from{ 0.0f };
    // Times what it is hurt, see Kit.
    float armor = 1.0f;
};
// All of it, full.
inline void equip(Weapon& weapon, Health& health, Loadout const& loadout)
{
    weapon = Weapon{};
    weapon.loadout = loadout;
    weapon.ammo = kGuns[gun_in(loadout, 0)].magazine;
    weapon.spare = kGuns[gun_in(loadout, 1)].magazine;
    weapon.charges = kKits[loadout.kit].charges;
    health.armor = kKits[loadout.kit].armor;
}

// The weapon as seen, in front of the camera.
COMPONENT(WeaponModel) {
};
// And what is on it.
COMPONENT(SightModel) {
};

// A charge stuck on a wall.
COMPONENT(Charge) {
    FIELD(float, left, 1.5f)
    glm::ivec3 block{ 0 };
    glm::vec3 normal{ 0.0f };
    ecs::entity by{ 0, 0 }; // who put it there
};

// A robot to bring down.
COMPONENT(Target) {
    FIELD(float, health, 100.0f)
    READ_ONLY_FIELD(bool, down, false)
    // Hit in the legs: it crouches, and stays there.
    READ_ONLY_FIELD(bool, crippled, false)
    // Seconds left to its start when hit, and which way it was pushed.
    float flinch = 0.0f;
    glm::vec3 push{ 0.0f };
    // EnemySystem's. Seconds left on its guard, and what it turns to then.
    READ_ONLY_FIELD(float, alarm, 0.0f)
    glm::vec3 watched{ 0.0f };
    // Where it looks when nothing happens, radians, and how far to each side
    // it turns from time to time.
    float home = 0.0f;
    float scan = 0.0f;
    float until_turn = 2.0f;
    float heading = 0.0f;
    // For how long it has seen the player.
    READ_ONLY_FIELD(float, seen, 0.0f)
    // 1: it knows that is somebody.
    READ_ONLY_FIELD(float, noticed, 0.0f)
    float cooldown = 0.0f;
    // Its arm, 0 to 1.
    float raised = 0.0f;
    // Which of Level::enemies it looks like.
    std::uint8_t look = 0;
    // Never leaves its place.
    FIELD(bool, stays, false)
    // Gone to see what it heard, or where it last saw somebody.
    READ_ONLY_FIELD(bool, hunts, false)
    // Of those, the one that goes all the way; the others keep an eye on the
    // place from elsewhere.
    READ_ONLY_FIELD(bool, leads, false)
    // Has an angle to hold, on `held`: a door, or where somebody may be.
    READ_ONLY_FIELD(bool, holds, false)
    glm::vec3 held{ 0.0f };
    // On its guard, it has picked the door to watch.
    bool guards = false;
    // The way it follows (Building::path), where that leads, and the seconds
    // left to get there.
    // Through a trapdoor, in units a second: 0 when it stands.
    float falling = 0.0f;
    std::vector<glm::vec3> path;
    // The nearest it came to the next point of it, and for how long no nearer.
    float nearest = 0.0f;
    float held_up = 0.0f;
    std::size_t points = 0;
    glm::vec3 goal{ 0.0f };
    float trip = 0.0f;
    // Seconds before it goes somewhere.
    float rest = 2.0f;
};

// The weapon in the hands of a robot, or of a SoldierBody, for the eyes only.
COMPONENT(HeldWeapon) {
    ecs::entity by{ 0, 0 };
    // Of a SoldierBody: what is on it, an entity of its own.
    bool sight = false;
};

enum class BodyPart { Head, Torso, Arm, Leg };

// On an entity attached to a bone of `target`.
COMPONENT(Hitbox) {
    ENUM_FIELD(BodyPart, part, BodyPart::Torso, "Head", "Torso", "Arm", "Leg")
    ecs::entity target{ 0, 0 };
};

// Over the whole screen, red when hit.
COMPONENT(HurtOverlay) {
};

// Hidden when aiming down the sights. A bar, `side` of the middle, wider
// apart when moving or shooting; the dot in the middle.
COMPONENT(Crosshair) {
    glm::vec2 side{ 0.0f };
};

// The HUD's, see Hud.hpp. A player, or a robot still up.
COMPONENT(HudPip) {
    static constexpr int kTeam = 8;
    static constexpr int kTargets = 40;
    bool team = false;
    int index = 0;
};
// Only while that value of ui::Values isn't empty.
COMPONENT(ShownWhen) {
    std::string value;
};
// On the crosshair: a hit, red for one brought down.
COMPONENT(HitMarker) {
};
// One of the dots around the crosshair, toward what hurt.
COMPONENT(HurtMark) {
    static constexpr int kDots = 5;
    int index = 0;
};
// Of the color of what the robots know.
COMPONENT(StealthPill) {
};

// What the sight shows when aiming: on the screen rather than in the lens,
// where a real one seems to be on the target too.
COMPONENT(Reticle) {
    int sight = 0; // of kSights
};

inline float damage_to(BodyPart part)
{
    switch (part) {
        // Dead, whatever the gun, the vest and the walls before.
        case BodyPart::Head: return 1000.0f;
        case BodyPart::Torso: return 40.0f;
        case BodyPart::Leg: return 25.0f;
        case BodyPart::Arm: break;
    }
    return 20.0f;
}

}

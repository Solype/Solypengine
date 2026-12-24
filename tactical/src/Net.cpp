#include "Net.hpp"
#include <algorithm>
#include <cmath>

namespace tactical {

namespace {

// What is left of a message once read: nothing, or it isn't one of ours.
bool done(net::ByteReader& in) { return in.ok() && in.remaining() == 0; }

void write_vec(net::ByteWriter& out, glm::vec3 value)
{
    for (int i = 0; i < 3; ++i)
        out.f32(value[i]);
}
glm::vec3 read_vec(net::ByteReader& in)
{
    glm::vec3 value;
    for (int i = 0; i < 3; ++i)
        value[i] = in.f32();
    return value;
}
bool finite(glm::vec3 value) { return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z); }

// 0 to 1, in a byte.
std::uint8_t small(float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); }
float large(std::uint8_t value) { return static_cast<float>(value) / 255.0f; }
// -1 to 1.
void write_way(net::ByteWriter& out, glm::vec3 way)
{
    for (int i = 0; i < 3; ++i)
        out.u8(small(way[i] * 0.5f + 0.5f));
}
glm::vec3 read_way(net::ByteReader& in)
{
    glm::vec3 way;
    for (int i = 0; i < 3; ++i)
        way[i] = std::round((large(in.u8()) * 2.0f - 1.0f) * 100.0f) / 100.0f;
    return way;
}

void put_style(net::ByteWriter& out, Style const& style)
{
    for (std::uint8_t const value : { style.outfit, style.skin, style.weapon, style.loadout.primary, style.loadout.secondary, style.loadout.kit,
             style.loadout.primary_sight, style.loadout.secondary_sight })
        out.u8(value);
}
Style take_style(net::ByteReader& in)
{
    Style style;
    for (std::uint8_t *const value : { &style.outfit, &style.skin, &style.weapon, &style.loadout.primary, &style.loadout.secondary, &style.loadout.kit,
             &style.loadout.primary_sight, &style.loadout.secondary_sight })
        *value = in.u8();
    return style;
}

void write_soldier(Soldier const& soldier, net::ByteWriter& out)
{
    SoldierState const& state = soldier.state;
    out.u32(state.round);
    out.u32(state.input_tick);
    write_vec(out, state.position);
    out.f32(state.yaw);
    out.f32(state.pitch);
    out.u8(small(state.crouch));
    out.u8(small(state.lean * 0.5f + 0.5f));
    out.f32(state.health);
    out.u8(state.ammo);
    out.u8(state.spare);
    out.u8(state.slot);
    out.u8(state.charges);
    out.u8(static_cast<std::uint8_t>(state.pace | (state.way << 2) | (state.reloading ? 32 : 0) | (state.in_the_air ? 64 : 0)));
    out.u8(small(state.aim));
    out.u8(static_cast<std::uint8_t>(state.stealth | (state.can_take_down ? 4 : 0)));
    out.u8(static_cast<std::uint8_t>(state.notice));
    out.u8(state.notices);
    out.u8(state.hits);
    write_vec(out, state.hurt_from);
    put_style(out, state.style);
}
bool read_soldier(net::ByteReader& in, Soldier& soldier)
{
    SoldierState state;
    state.round = in.u32();
    state.input_tick = in.u32();
    state.position = read_vec(in);
    state.yaw = in.f32();
    state.pitch = in.f32();
    state.crouch = large(in.u8());
    float const lean = large(in.u8()) * 2.0f - 1.0f;
    state.lean = std::abs(lean) < 0.01f ? 0.0f : lean;
    state.health = in.f32();
    state.ammo = in.u8();
    state.spare = in.u8();
    state.slot = in.u8();
    state.charges = in.u8();
    std::uint8_t const moving = in.u8();
    state.pace = moving & 3;
    state.way = (moving >> 2) & 7;
    state.reloading = (moving & 32) != 0;
    state.in_the_air = (moving & 64) != 0;
    state.aim = large(in.u8());
    std::uint8_t const flags = in.u8();
    state.stealth = flags & 3;
    state.can_take_down = (flags & 4) != 0;
    std::uint8_t const notice = in.u8();
    state.notices = in.u8();
    state.hits = in.u8();
    state.hurt_from = read_vec(in);
    state.style = take_style(in);
    if (!done(in) || !finite(state.hurt_from) || !finite(state.position) || !finite({ state.yaw, state.pitch, state.health }) || state.stealth > 2 || !exists(state.style) || state.slot > 1
        || notice > static_cast<std::uint8_t>(Notice::Friend))
        return false;
    state.notice = static_cast<Notice>(notice);
    soldier.state = state;
    return true;
}

void write_target(Target const& target, net::ByteWriter& out)
{
    out.u8(static_cast<std::uint8_t>((target.down ? 1 : 0) | (target.crippled ? 2 : 0)));
    out.u8(target.look);
    out.u8(small(target.raised));
    out.u8(small(target.flinch));
    write_way(out, target.push);
}
bool read_target(net::ByteReader& in, Target& target)
{
    std::uint8_t const flags = in.u8();
    std::uint8_t const look = in.u8();
    float const raised = large(in.u8());
    float const flinch = large(in.u8());
    glm::vec3 const push = read_way(in);
    if (!done(in) || look >= enemy::kModelPaths.size())
        return false;
    target.look = look;
    target.down = (flags & 1) != 0;
    target.crippled = (flags & 2) != 0;
    target.raised = raised;
    target.flinch = flinch;
    target.push = push;
    return true;
}

// Which clip, not where it is: each side plays it from when it learns of it.
void write_animation(components3d::SkeletalAnimation const& animation, net::ByteWriter& out)
{
    out.u8(static_cast<std::uint8_t>(animation.clip));
    out.u8(animation.looping ? 1 : 0);
}
bool read_animation(net::ByteReader& in, components3d::SkeletalAnimation& animation)
{
    int const clip = in.u8();
    bool const looping = in.u8() != 0;
    if (!done(in))
        return false;
    if (clip != animation.clip)
        animation.time = 0.0f;
    animation.clip = clip;
    animation.looping = looping;
    animation.fade = 0.15f;
    return true;
}

void write_charge(Charge const& charge, net::ByteWriter& out) { write_way(out, charge.normal); }
bool read_charge(net::ByteReader& in, Charge& charge)
{
    charge.normal = read_way(in);
    return done(in);
}

// Of all that is written here and of what it counts in (kGuns, kSights...).
// Change it with them: two versions read each other wrong, and a player no one
// can read isn't there. Over any `round`, which came first before it.
constexpr std::uint16_t kVersion = 0xA002;

void write_mission(Mission const& mission, net::ByteWriter& out)
{
    out.u16(kVersion);
    out.u32(mission.round);
    out.u32(mission.seed);
    out.f32(mission.time);
    for (int const count : { mission.targets, mission.targets_down, mission.shots, mission.shots_hit })
        out.u16(static_cast<std::uint16_t>(std::clamp(count, 0, 0xFFFF)));
    out.u8(mission.lost ? 1 : 0);
}
bool read_mission(net::ByteReader& in, Mission& mission)
{
    Mission read;
    if (in.u16() != kVersion) {
        mission = {};
        mission.other_version = true;
        return true;
    }
    read.round = in.u32();
    read.seed = in.u32();
    read.time = in.f32();
    for (int *count : { &read.targets, &read.targets_down, &read.shots, &read.shots_hit })
        *count = in.u16();
    read.lost = in.u8() != 0;
    if (!done(in) || !std::isfinite(read.time))
        return false;
    mission = read;
    return true;
}

}

void register_replication(net::Replication& replication)
{
    replication.add<ecs::Transform>(wire::kTransform, net::write_transform, net::read_transform);
    // A client's own player is where it predicts it.
    replication.keep_local(wire::kTransform);
    replication.add<Soldier>(wire::kSoldier, write_soldier, read_soldier);
    replication.add<Target>(wire::kTarget, write_target, read_target);
    replication.add<components3d::SkeletalAnimation>(wire::kAnimation, write_animation, read_animation);
    replication.add<Crate>(wire::kCrate, net::write_nothing<Crate>, net::read_nothing<Crate>);
    replication.add<Charge>(wire::kCharge, write_charge, read_charge);
    replication.add<Mission>(wire::kMission, write_mission, read_mission);
}

std::vector<net::Bytes> write_effects(std::vector<Effect> const& effects)
{
    constexpr std::size_t kEach = 30;
    std::vector<net::Bytes> messages;
    for (std::size_t i = 0; i < effects.size(); ++i) {
        if (i % kEach == 0)
            messages.push_back({ wire::kEffects });
        Effect const& effect = effects[i];
        net::ByteWriter out(messages.back());
        out.u8(static_cast<std::uint8_t>(effect.kind));
        out.u16(effect.by);
        write_vec(out, effect.from);
        write_vec(out, effect.to);
        write_way(out, effect.normal);
    }
    return messages;
}

bool read_effects(std::span<std::uint8_t const> message, std::vector<Effect>& effects)
{
    net::ByteReader in(message);
    in.u8();
    std::vector<Effect> read;
    while (in.remaining() > 0) {
        Effect effect;
        std::uint8_t const kind = in.u8();
        effect.by = in.u16();
        effect.from = read_vec(in);
        effect.to = read_vec(in);
        effect.normal = read_way(in);
        if (!in.ok() || kind > static_cast<std::uint8_t>(Effect::Kind::Pierce) || !finite(effect.from) || !finite(effect.to))
            return false;
        effect.kind = static_cast<Effect::Kind>(kind);
        read.push_back(effect);
    }
    effects = std::move(read);
    return in.ok();
}

std::vector<net::Bytes> write_broken(Broken const& broken)
{
    constexpr std::size_t kEach = 350;
    std::vector<net::Bytes> messages;
    for (std::size_t i = 0; i < broken.blocks.size(); ++i) {
        if (i % kEach == 0) {
            messages.push_back({ wire::kBroken });
            net::ByteWriter out(messages.back());
            out.u32(broken.round);
            out.u16(broken.by);
            write_way(out, broken.direction);
            out.f32(broken.speed);
        }
        net::ByteWriter out(messages.back());
        for (int axis = 0; axis < 3; ++axis)
            out.u8(static_cast<std::uint8_t>(broken.blocks[i][axis]));
    }
    return messages;
}
static_assert(kBlocks.x <= 256 && kBlocks.y <= 256 && kBlocks.z <= 256, "a byte for each axis of a block");

bool read_broken(std::span<std::uint8_t const> message, Broken& broken)
{
    net::ByteReader in(message);
    in.u8();
    Broken read;
    read.round = in.u32();
    read.by = in.u16();
    read.direction = read_way(in);
    read.speed = in.f32();
    while (in.remaining() > 0) {
        glm::ivec3 block;
        for (int axis = 0; axis < 3; ++axis)
            block[axis] = in.u8();
        read.blocks.push_back(block);
    }
    if (!in.ok() || !std::isfinite(read.speed))
        return false;
    broken = std::move(read);
    return true;
}

net::Bytes write_style(Style const& style)
{
    net::Bytes message;
    net::ByteWriter out(message);
    out.u8(wire::kStyle);
    put_style(out, style);
    return message;
}

bool read_style(std::span<std::uint8_t const> message, Style& style)
{
    net::ByteReader in(message);
    if (in.u8() != wire::kStyle)
        return false;
    Style const read = take_style(in);
    if (!done(in) || !exists(read))
        return false;
    style = read;
    return true;
}

net::Bytes write_moved(std::vector<Moved> const& moves)
{
    net::Bytes message;
    net::ByteWriter out(message);
    out.u8(wire::kMoved);
    out.u32(moves.empty() ? 0 : moves.front().round);
    for (Moved const& moved : moves) {
        out.u32(moved.tick);
        write_vec(out, moved.position);
        // To the 256th of a tick.
        auto const seen = static_cast<std::uint64_t>(std::clamp(moved.seen, 0.0, 4294967295.0) * 256.0);
        out.u32(static_cast<std::uint32_t>(seen >> 8));
        out.u8(static_cast<std::uint8_t>(seen & 0xFF));
    }
    return message;
}

bool read_moved(std::span<std::uint8_t const> message, std::vector<Moved>& moves)
{
    net::ByteReader in(message);
    in.u8();
    std::uint32_t const round = in.u32();
    std::vector<Moved> read;
    while (in.ok() && in.remaining() > 0) {
        Moved moved{ .round = round, .tick = in.u32(), .position = read_vec(in) };
        moved.seen = static_cast<double>(in.u32());
        moved.seen += static_cast<double>(in.u8()) / 256.0;
        if (!in.ok() || !finite(moved.position) || read.size() >= wire::kMovedRepeated)
            return false;
        read.push_back(moved);
    }
    moves = std::move(read);
    return in.ok();
}

bool simulates(ecs::registry& reg)
{
    auto level = reg.resource<Level>();
    return !level.is_valid() || level->simulates();
}
bool has_screen(ecs::registry& reg)
{
    auto level = reg.resource<Level>();
    return !level.is_valid() || !level->headless;
}

}

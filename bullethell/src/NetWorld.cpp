#include "NetWorld.hpp"
#include "DiegeticSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include "net/NetworkSystems.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace bullethell {

namespace {

bool finite(float value) { return std::isfinite(value); }

// A component's bytes are exactly what its reader takes: anything left
// over means a malformed snapshot.
bool done(net::ByteReader& in) { return in.ok() && in.remaining() == 0; }

void write_dying(Dying const& dying, net::ByteWriter& out) { out.f32(dying.remaining); }
bool read_dying(net::ByteReader& in, Dying& dying)
{
    float const remaining = in.f32();
    if (!done(in) || !finite(remaining))
        return false;
    // `started` is this side's own (EnemyDeathSystem).
    dying.remaining = remaining;
    return true;
}

void write_animation(components3d::SkeletalAnimation const& anim, net::ByteWriter& out)
{
    out.u8(static_cast<std::uint8_t>(std::clamp(anim.clip, 0, 255)));
    out.f32(anim.time);
    out.f32(anim.speed);
    out.u8(static_cast<std::uint8_t>((anim.looping ? 1 : 0) | (anim.playing ? 2 : 0)));
}
bool read_animation(net::ByteReader& in, components3d::SkeletalAnimation& anim)
{
    std::uint8_t const clip = in.u8();
    float const time = in.f32();
    float const speed = in.f32();
    std::uint8_t const flags = in.u8();
    if (!done(in) || !finite(time) || !finite(speed))
        return false;
    anim.clip = clip;
    anim.time = time;
    anim.speed = speed;
    anim.looping = (flags & 1) != 0;
    anim.playing = (flags & 2) != 0;
    return true;
}

void write_prop_look(PropLook const& look, net::ByteWriter& out)
{
    out.u8(static_cast<std::uint8_t>(look.kind));
    out.f32(look.size);
}
bool read_prop_look(net::ByteReader& in, PropLook& look)
{
    std::uint8_t const kind = in.u8();
    float const size = in.f32();
    if (!done(in) || kind > static_cast<std::uint8_t>(PropLook::Kind::Screen) || !finite(size) || size <= 0.0f)
        return false;
    look.kind = static_cast<PropLook::Kind>(kind);
    look.size = size;
    return true;
}

void write_health(Health const& health, net::ByteWriter& out)
{
    out.u8(static_cast<std::uint8_t>(std::clamp(health.current, 0, 255)));
    out.u8(static_cast<std::uint8_t>(std::clamp(health.max, 0, 255)));
    out.f32(health.invulnerable_timer);
}
bool read_health(net::ByteReader& in, Health& health)
{
    std::uint8_t const current = in.u8();
    std::uint8_t const max = in.u8();
    float const timer = in.f32();
    if (!done(in) || !finite(timer))
        return false;
    health.current = current;
    health.max = max;
    health.invulnerable_timer = timer;
    return true;
}

void write_arena(ArenaState const& arena, net::ByteWriter& out)
{
    out.f32(arena.survived_time);
    out.u32(static_cast<std::uint32_t>(std::max(arena.kills, 0)));
    out.u8(arena.night ? 1 : 0);
    out.u8(arena.auto_spawn ? 1 : 0);
    out.u32(arena.dungeon_seed);
}
bool read_arena(net::ByteReader& in, ArenaState& arena)
{
    float const survived = in.f32();
    std::uint32_t const kills = in.u32();
    std::uint8_t const night = in.u8();
    std::uint8_t const auto_spawn = in.u8();
    std::uint32_t const dungeon_seed = in.u32();
    if (!done(in) || !finite(survived))
        return false;
    arena.survived_time = survived;
    arena.kills = static_cast<int>(std::min<std::uint32_t>(kills, 1'000'000'000u));
    arena.night = night != 0;
    arena.auto_spawn = auto_spawn != 0;
    arena.dungeon_seed = dungeon_seed;
    return true;
}

}

void register_replication(net::Replication& replication)
{
    replication.add<ecs::Transform>(kReplicatedTransform, net::write_transform, net::read_transform);
    replication.add<PlayerAvatar>(kReplicatedAvatar, net::write_nothing<PlayerAvatar>, net::read_nothing<PlayerAvatar>);
    // A robot's own state (timers, landed) is the server's alone.
    replication.add<Enemy>(kReplicatedEnemy, net::write_nothing<Enemy>, net::read_nothing<Enemy>);
    replication.add<Dying>(kReplicatedDying, write_dying, read_dying);
    replication.add<components3d::SkeletalAnimation>(kReplicatedAnimation, write_animation, read_animation);
    replication.add<PlayerBullet>(kReplicatedPlayerBullet, net::write_nothing<PlayerBullet>, net::read_nothing<PlayerBullet>);
    replication.add<EnemyBullet>(kReplicatedEnemyBullet, net::write_nothing<EnemyBullet>, net::read_nothing<EnemyBullet>);
    replication.add<PropLook>(kReplicatedPropLook, write_prop_look, read_prop_look);
    replication.add<Health>(kReplicatedHealth, write_health, read_health);
    replication.add<ArenaState>(kReplicatedArena, write_arena, read_arena);
}

}

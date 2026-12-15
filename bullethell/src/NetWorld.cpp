#include "NetWorld.hpp"
#include "DiegeticSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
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
}
bool read_arena(net::ByteReader& in, ArenaState& arena)
{
    float const survived = in.f32();
    std::uint32_t const kills = in.u32();
    std::uint8_t const night = in.u8();
    std::uint8_t const auto_spawn = in.u8();
    if (!done(in) || !finite(survived))
        return false;
    arena.survived_time = survived;
    arena.kills = static_cast<int>(std::min<std::uint32_t>(kills, 1'000'000'000u));
    arena.night = night != 0;
    arena.auto_spawn = auto_spawn != 0;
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

void ReplicateWorldSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto& replicated = sys.components<net::Replicated>();
    auto mark = [&](ecs::entity entity) {
        if (!replicated.contains(entity))
            command.add_component(entity, net::Replicated {});
    };
    for (auto [entity, enemy] : sys.query<Enemy>())
        mark(entity);
    for (auto [entity, bullet] : sys.query<PlayerBullet>())
        mark(entity);
    for (auto [entity, bullet] : sys.query<EnemyBullet>())
        mark(entity);
    for (auto [entity, prop] : sys.query<Prop>())
        mark(entity);

    auto stats = sys.resource<Stats>();
    auto controls = sys.resource<ArenaControls>();
    for (auto [entity, arena] : sys.query<ArenaState>()) {
        if (stats.is_valid()) {
            arena.survived_time = stats->survived_time;
            arena.kills = stats->kills;
        }
        if (controls.is_valid()) {
            arena.night = controls->night;
            arena.auto_spawn = controls->auto_spawn;
        }
    }
}

WorldVisualSystem::WorldVisualSystem(renderer::AssetId robot_model, renderer::AssetId feed)
    : _robot_model(robot_model), _feed(feed)
{
}

void WorldVisualSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto& globals = sys.components<ecs::GlobalTransform>();
    auto& meshes = sys.components<components3d::MeshRenderer>();
    auto& spheres = sys.components<components3d::Sphere3D>();
    auto& cuboids = sys.components<components3d::Cuboid>();

    auto placed = [&](ecs::entity entity) {
        if (!globals.contains(entity))
            command.add_component(entity, ecs::GlobalTransform {});
    };

    for (auto [entity, enemy] : sys.query<Enemy>()) {
        if (meshes.contains(entity))
            continue;
        placed(entity);
        components3d::MeshRenderer mesh;
        mesh.model = _robot_model;
        mesh.rotation = robot::kRotation;
        mesh.scale = robot::kScale;
        command.add_component(entity, std::move(mesh));
        command.add_component(entity, enemy_marker_text());
        command.add_component(entity, enemy_marker_anchor());
    }

    auto bullet = [&](ecs::entity entity, renderer::Color color) {
        if (spheres.contains(entity))
            return;
        placed(entity);
        command.add_component(entity, components3d::Sphere3D { 4.0f, color });
        command.add_component(entity, components3d::NotOccluding {});
    };
    for (auto [entity, tag] : sys.query<PlayerBullet>())
        bullet(entity, renderer::Color::White);
    for (auto [entity, tag] : sys.query<EnemyBullet>())
        bullet(entity, renderer::Color::Red);

    // Same looks as scenes/arena.json's crates and balls.
    for (auto [entity, look] : sys.query<PropLook>()) {
        if (cuboids.contains(entity) || spheres.contains(entity))
            continue;
        placed(entity);
        if (look.kind == PropLook::Kind::Ball) {
            command.add_component(entity, components3d::Sphere3D { look.size, renderer::Color::from_rgba8(235, 120, 40), 1.5f });
            continue;
        }
        command.add_component(entity,
            components3d::Cuboid { glm::vec3 { look.size }, renderer::Color::from_rgba8(150, 105, 62), 0.2f });
        if (look.kind == PropLook::Kind::Screen) {
            components3d::Material material;
            material.texture = _feed;
            command.add_component(entity, std::move(material));
        }
    }

    auto stats = sys.resource<Stats>();
    auto controls = sys.resource<ArenaControls>();
    for (auto [entity, arena] : sys.query<ArenaState>()) {
        if (stats.is_valid()) {
            stats->survived_time = arena.survived_time;
            stats->kills = arena.kills;
        }
        if (controls.is_valid()) {
            controls->night = arena.night;
            // Shown on the terminal; the server alone drops robots.
            controls->auto_spawn = arena.auto_spawn;
        }
    }
}

void NightLightSystem::execute(float, Accessor sys, ecs::Command&)
{
    auto controls = sys.resource<ArenaControls>();
    if (!controls.is_valid())
        return;
    bool const night = controls->night;
    if (night == _night)
        return;
    _night = night;
    for (auto [entity, light, name] : sys.query<components3d::Light, ecs::Name>()) {
        if (name.value != kSunName && name.value != kAmbientName)
            continue;
        if (night) {
            _day_intensity[entity] = light.intensity;
            light.intensity = name.value == kSunName ? 0.08f : 0.12f;
        } else if (auto const day = _day_intensity.find(entity); day != _day_intensity.end()) {
            light.intensity = day->second;
        }
    }
    if (!night)
        _day_intensity.clear();
}

void TerminalRequestSystem::execute(float dt, Accessor sys, ecs::Command&)
{
    for (auto& [client, cooldown] : _heal_cooldown)
        cooldown = std::max(0.0f, cooldown - dt);
    if (auto peers = sys.event<net::PeerEvent>(); peers.is_valid())
        for (auto const& event : peers->read())
            if (event.kind == net::PeerEvent::Kind::Disconnected)
                _heal_cooldown.erase(event.client);

    auto messages = sys.event<net::Message>();
    auto controls = sys.resource<ArenaControls>();
    if (!messages.is_valid() || !controls.is_valid())
        return;
    for (auto const& message : messages->read()) {
        if (message.data.size() != 2 || message.data[0] != kTerminalMessage)
            continue;
        switch (message.data[1]) {
        case 0:
            controls->night = !controls->night;
            break;
        case 2: {
            float& cooldown = _heal_cooldown[message.client];
            if (cooldown > 0.0f)
                break;
            for (auto [entity, owner, avatar, health] : sys.query<net::Owner, PlayerAvatar, Health>()) {
                if (owner.client != message.client || health.current >= health.max)
                    continue;
                health.current += 1;
                cooldown = kHealCooldown;
            }
            break;
        }
        case 3:
            controls->auto_spawn = !controls->auto_spawn;
            break;
        default:
            break;
        }
    }
}

}

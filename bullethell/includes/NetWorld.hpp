#pragma once

#include "ArenaControls.hpp"
#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Health.hpp"
#include "NetPlayers.hpp"
#include "Prop.hpp"
#include "Stats.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Name.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/RenderId.hpp"
#include "graphics/components3d.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"
#include <cstdint>
#include <unordered_map>

// Multiplayer: the world (NetworkPlan.md, stage 3).
//
// The server is the only one simulating: robots drop around the players
// and chase the nearest one, every player fires (the clients' through
// the inputs they send), bullets hit robots, players and scenery, and
// props get shoved, all as in solo. It replicates robots (with their
// animation and death), bullets, loose props, every player's health, and
// the scores and night of the run. A client simulates none of that: it
// draws the copies (WorldVisualSystem), and asks the server for what its
// terminal does to the shared world (night, a heal, a robot) with a
// kTerminalMessage. Pillars and the floor are static: each side has its
// own.
namespace bullethell {

// Replication ids, after kReplicatedTransform and kReplicatedAvatar.
inline constexpr std::uint16_t kReplicatedEnemy = 3;
inline constexpr std::uint16_t kReplicatedDying = 4;
inline constexpr std::uint16_t kReplicatedAnimation = 5;
inline constexpr std::uint16_t kReplicatedPlayerBullet = 6;
inline constexpr std::uint16_t kReplicatedEnemyBullet = 7;
inline constexpr std::uint16_t kReplicatedPropLook = 8;
inline constexpr std::uint16_t kReplicatedHealth = 9;
inline constexpr std::uint16_t kReplicatedArena = 10;

// Client -> server, reliable: [kTerminalMessage, entry], a terminal entry
// (TerminalSystem's index) used on that client.
inline constexpr std::uint8_t kTerminalMessage = net::kFirstGameMessage;

// Registers bullethell's replicated components in `replication` (both
// sides, same ids).
void register_replication(net::Replication& replication);

// Server, every tick: marks what it creates for replication (robots,
// bullets, props: they're made the same way solo), and keeps the
// ArenaState entity up to date with the scores and the night.
class ReplicateWorldSystem : public ecs::BaseSystem<
    ecs::Components<Enemy, PlayerBullet, EnemyBullet, Prop, net::Replicated, ArenaState>,
    ecs::Resources<Stats, ArenaControls>
> {
public:
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

// Client, every frame (after the snapshot is applied): gives the copies
// what the server's originals are drawn with — the robot's model and its
// marker, the bullets' spheres, the props' shapes — and takes the scores
// and the night from the ArenaState copy.
class WorldVisualSystem : public ecs::BaseSystem<
    ecs::Components<Enemy, PlayerBullet, EnemyBullet, PropLook, ArenaState, ecs::GlobalTransform,
        components3d::MeshRenderer, components3d::Sphere3D, components3d::Cuboid, components3d::Material,
        components3d::NotOccluding, components2d::Text, components2d::WorldAnchor>,
    ecs::Resources<Stats, ArenaControls>
> {
public:
    // `robot_model`: Robot.glb; `feed`: the security camera's feed, shown
    // on the pyramid's top crate (PropLook::Kind::Screen).
    WorldVisualSystem(renderer::AssetId robot_model, renderer::AssetId feed);
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    renderer::AssetId _robot_model;
    renderer::AssetId _feed;
};

// Every frame, everywhere: the sun and the fill light follow
// ArenaControls::night (switched by the terminal, or by the server). They
// are the scene's lights named kSunName and kAmbientName. Touched only when
// the night falls or ends: the day's intensities are the scene's own.
inline constexpr char const *kSunName = "Sun";
inline constexpr char const *kAmbientName = "Ambient light";

class NightLightSystem : public ecs::BaseSystem<
    ecs::Components<components3d::Light, ecs::Name>,
    ecs::Resources<ArenaControls>
> {
public:
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    bool _night = false;
    // By entity, while it's night.
    std::unordered_map<std::size_t, float> _day_intensity;
};

// Server, every tick: carries out the terminal entries clients used —
// night, a heal for that client's player (once per kHealCooldown each), a
// robot. The camera pan stays the client's own business.
class TerminalRequestSystem : public ecs::BaseSystem<
    ecs::Components<net::Owner, PlayerAvatar, Health>,
    ecs::Resources<ArenaControls>,
    ecs::Events<net::Message, net::PeerEvent>
> {
public:
    static constexpr float kHealCooldown = 15.0f;
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    std::unordered_map<net::ClientId, float> _heal_cooldown;
};

}

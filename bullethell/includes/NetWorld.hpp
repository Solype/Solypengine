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

}

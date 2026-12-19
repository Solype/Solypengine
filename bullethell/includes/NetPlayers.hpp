#pragma once

#include "Avatar.hpp"
#include "Health.hpp"
#include "components/GlobalTransform.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"
#include <cstdint>
#include <limits>
#include <vector>

// Multiplayer: the players (NetworkPlan.md, stage 2; see NetWorld.hpp for
// the rest of the world, stage 3).
//
// The server simulates one player per connected client, driven by the
// input::PlayerInput that client sends, and replicates every player's
// Transform and Health. Each client draws the others as cubes, and its
// own player (its net::LocalAvatar) follows what the server says: no
// local physics, no prediction, so it moves one round trip late. A
// windowed server (--server without --headless) plays too and is seen by
// everyone.
namespace bullethell {

// Replication ids of what bullethell replicates (both sides).
inline constexpr std::uint16_t kReplicatedTransform = 1;
inline constexpr std::uint16_t kReplicatedAvatar = 2;

// Time between two shots while fire is held.
inline constexpr float kFireInterval = 0.15f;

// For ecs::SystemSetup::only_if. The world is simulated solo and on the
// server; a client only draws what the server sends (NetWorld.hpp).
bool simulates_world(ecs::registry& reg);
bool is_server(ecs::registry& reg);
bool is_client(ecs::registry& reg);

// The color of the player of client `client` (0: the local or host one).
renderer::Color player_color(net::ClientId client);

// Where the player of client `client` starts, and comes back after a
// death online: on a circle around the start (0: the start itself).
Vec3 spawn_point(net::ClientId client);

// A player facing its yaw axis: the way the camera behind it reads it back
// (forward is -local Y).
Quat player_rotation(float yaw);

// Moves a player from its input: horizontal velocity relative to the yaw
// axis, a jump when standing on something, facing the yaw. Returns the
// facing as a ground direction. Shared by the local player
// (PlayerControlSystem) and the remote ones.
glm::vec2 drive_player(ecs::Transform& transform, physics::RigidBody3D& body, input::PlayerInput const& input);

// A PlayerBullet from the barrel of a player standing at `position`,
// facing `forward`.
void fire_player_bullet(ecs::Command& command, Vec3 position, glm::vec2 forward);

// Where the players this process simulates are: avatars with a body and
// health (solo: the player; server: everyone's, the host's included; a
// dedicated server's own player has no body, so it doesn't count).
// The calling system declares PlayerAvatar, Transform, RigidBody3D and
// Health.
template<typename Accessor>
std::vector<Vec3> live_player_positions(Accessor& sys)
{
    std::vector<Vec3> positions;
    for (auto [entity, avatar, transform, body, health] :
        sys.template query<PlayerAvatar, ecs::Transform, physics::RigidBody3D, Health>())
        positions.push_back(transform.get_local_position());
    return positions;
}

// The one of `positions` nearest to `from` on the ground, and how far it
// is; false (and an infinite distance) if there are none.
inline bool nearest_player(std::vector<Vec3> const& positions, Vec3 from, Vec3& nearest, float& distance)
{
    distance = std::numeric_limits<float>::infinity();
    for (Vec3 const& position : positions) {
        float const d = glm::length(glm::vec2 { position.x - from.x, position.y - from.y });
        if (d < distance) {
            distance = d;
            nearest = position;
        }
    }
    return !positions.empty();
}

}

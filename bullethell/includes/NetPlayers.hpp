#pragma once

#include "components/GlobalTransform.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"
#include <cstdint>

// Multiplayer, first version (NetworkPlan.md, stage 2: players only).
//
// The server simulates one player per connected client, driven by the
// input::PlayerInput that client sends, and replicates every player's
// Transform. Each client draws the others as cubes, and its own player
// (its net::LocalAvatar) follows what the server says: no local physics,
// no prediction, so it moves one round trip late. A windowed server
// (--server without --headless) plays too and is seen by everyone.
// Robots, bullets and the rest of the world stay local to each process.
namespace bullethell {

// Replication ids of what bullethell replicates (both sides).
inline constexpr std::uint16_t kReplicatedTransform = 1;
inline constexpr std::uint16_t kReplicatedAvatar = 2;

// Component, replicated: this entity is a player (local or remote).
struct PlayerAvatar {};

// Component, local: the avatar has its barrel already (AvatarVisualSystem
// leaves it alone). The local player gets it from the start.
struct AvatarDressed {};

// Component, local: a piece AvatarVisualSystem added to the avatar with
// network id `avatar` (parented to it); deleted when that avatar is gone.
struct AvatarPart {
    std::uint32_t avatar = 0;
};

// Moves a player from its input: horizontal velocity relative to the yaw
// axis, a jump when standing on something, facing the yaw. Returns the
// facing as a ground direction. Shared by the local player
// (PlayerControlSystem) and the remote ones.
glm::vec2 drive_player(ecs::Transform& transform, physics::RigidBody3D& body, input::PlayerInput const& input);

// Server, every tick: a player body for each client that connects (spread
// around the start), deleted when it leaves.
class NetPlayerSpawnSystem : public ecs::BaseSystem<
    ecs::Components<net::Owner, PlayerAvatar>,
    ecs::Resources<net::Network>,
    ecs::Events<net::PeerEvent>
> {
public:
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

// Server, every tick: drives the clients' players from the inputs they
// sent (the host's own goes through PlayerControlSystem). No firing yet.
class RemotePlayerControlSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::RigidBody3D, input::PlayerInput, net::Owner, PlayerAvatar>
> {
public:
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

// Both sides, every frame: gives the other players a body to look at (a
// cube in their client's color, and a barrel), and removes the barrel of
// a player that left.
class AvatarVisualSystem : public ecs::BaseSystem<
    ecs::Components<PlayerAvatar, AvatarDressed, AvatarPart, net::Replicated, net::Owner,
        components3d::Cuboid, ecs::GlobalTransform, ecs::Transform>
> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

// Registers bullethell's replicated components in `replication`.
void register_replication(net::Replication& replication);

}

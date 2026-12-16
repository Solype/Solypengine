#include "NetPlayerSpawnSystem.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "Health.hpp"
#include "NetPlayers.hpp"
#include "components/Collider3D.hpp"
#include "components/GlobalTransform.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "ecs/Command.hpp"
#include "input/PlayerInput.hpp"
#include "net/NetworkSystems.hpp"
#include <utility>
#include <vector>

namespace bullethell {

void NetPlayerSpawnSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(is_server).after<net::NetworkReceiveSystem>();
}

void NetPlayerSpawnSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto network = sys.resource<net::Network>();
    if (!network.is_valid() || !network->is_server())
        return;
    auto events = sys.event<net::PeerEvent>();
    if (!events.is_valid())
        return;
    std::vector<net::PeerEvent> const list = events->read();

    for (auto const& event : list) {
        if (event.kind == net::PeerEvent::Kind::Connected) {
            // On a circle around the start, so they don't spawn inside
            // each other.
            ecs::Transform transform;
            transform.set_local_position(spawn_point(event.client));

            auto collider = physics::Collider3D::box({ 8.f, 8.f, 8.f });
            collider.offset = { 0.f, 0.f, 8.f };
            collider.friction = 0.f;
            collider.channels = channel::kSolid | channel::kEnemyShots;
            physics::RigidBody3D body;
            body.mass = 3.f;
            body.lock_rotation = true;
            body.can_sleep = false;
            input::PlayerInput input;
            input.axes[controls::kYawAxis] = controls::kStartYaw;
            input.axes[controls::kPitchAxis] = controls::kStartPitch;

            command.create_entity(
                ecs::GlobalTransform {},
                std::move(transform),
                std::move(collider),
                std::move(body),
                std::move(input),
                net::Owner { event.client },
                net::Replicated {},
                PlayerAvatar {},
                Health {},
                Gun {});
        } else if (event.kind == net::PeerEvent::Kind::Disconnected) {
            for (auto [entity, owner, avatar] : sys.query<net::Owner, PlayerAvatar>())
                if (owner.client == event.client)
                    command.delete_entity(entity);
        }
    }
}

}

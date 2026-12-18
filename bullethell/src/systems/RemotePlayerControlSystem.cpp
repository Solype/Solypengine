#include "RemotePlayerControlSystem.hpp"
#include "Controls.hpp"
#include "NetPlayers.hpp"
#include "net/NetworkSystems.hpp"

namespace bullethell {

void RemotePlayerControlSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(is_server).after<net::NetworkReceiveSystem>();
}

void RemotePlayerControlSystem::execute(float dt, Accessor sys, ecs::Command& command)
{
    for (auto [entity, transform, body, input, owner, avatar, gun] :
        sys.query<ecs::Transform, physics::RigidBody3D, input::PlayerInput, net::Owner, PlayerAvatar, Gun>()) {
        if (owner.client == 0)
            continue;
        glm::vec2 const forward = drive_player(transform, body, input);
        gun.cooldown -= dt;
        if (input.held(controls::kFire) && gun.cooldown <= 0.0f) {
            gun.cooldown = kFireInterval;
            fire_player_bullet(command, transform.get_local_position(), forward);
        }
    }
}

}

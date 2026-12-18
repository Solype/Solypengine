#include "TerminalRequestSystem.hpp"
#include "Dungeon.hpp"
#include "NetPlayers.hpp"
#include "NetWorld.hpp"
#include "net/NetworkSystems.hpp"
#include <algorithm>

namespace bullethell {

void TerminalRequestSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(is_server).after<net::NetworkReceiveSystem>();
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
        case 4:
            controls->dungeon_seed = random_dungeon_seed();
            break;
        default:
            break;
        }
    }
}

}

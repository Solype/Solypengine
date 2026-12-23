#include "NetSendSystem.hpp"
#include "Controls.hpp"
#include "GameSystem.hpp"
#include <algorithm>

using namespace tactical;

namespace {

// More than anybody runs or falls, in a tick, and some for what the server
// did meanwhile.
constexpr float kMostPerTick = 22.0f;
constexpr float kSlack = 80.0f;

// What its player says of the input just played, if it can be.
void believe(Level const& level, Soldier& soldier, std::uint32_t tick, ecs::Transform& transform)
{
    while (!soldier.moves.empty() && soldier.moves.front().tick < tick)
        soldier.moves.pop_front();
    if (soldier.moves.empty() || soldier.moves.front().tick != tick || soldier.moves.front().round != level.round)
        return;
    glm::vec3 const said = soldier.moves.front().position;
    std::uint32_t const before = soldier.state.input_tick;
    auto const ticks = static_cast<float>(std::min(tick > before ? tick - before : 0u, 120u));
    if (glm::distance(said, soldier.state.position) > kSlack + kMostPerTick * ticks || said.z < -5.0f
        || level.building.trace(said + glm::vec3(0.0f, 0.0f, 45.0f), { 0.0f, 0.0f, 1.0f }, 1.0f))
        return;
    transform.set_local_position(said);
}

}

void NetSendSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<GameSystem>();
}

void NetSendSystem::execute(float, Accessor sys, ecs::Command&)
{
    auto locked = sys.resource<Level>().operator->();
    Level& level = *locked.operator->();
    if (!level.simulates()) {
        level.noises.clear();
        auto& transform = sys.get<ecs::Transform>(level.player);
        auto& weapon = sys.get<Weapon>(level.player);
        auto state = sys.resource<ecs::EngineState>();
        if (transform && weapon && state.is_valid()) {
            auto const tick = static_cast<std::uint32_t>(state->tick);
            double seen = 0.0;
            if (auto replication = sys.resource<net::Replication>(); replication.is_valid())
                seen = replication->presented_tick();
            level.predicted[tick % level.predicted.size()] = { tick, transform->get_local_position(), weapon->slot, weapon->ammo, weapon->spare, seen };
            std::vector<Moved> moves;
            for (std::uint32_t at = tick - std::min<std::uint32_t>(tick, wire::kMovedRepeated - 1); at <= tick; ++at)
                if (Predicted const& was = level.predicted[at % level.predicted.size()]; was.tick == at)
                    moves.push_back({ level.round, at, was.position, was.seen });
            auto network = sys.resource<net::Network>();
            if (level.round != 0 && network.is_valid())
                network->send(net::Channel::Unreliable, write_moved(moves));
            auto& soldier = sys.get<Soldier>(level.player);
            if (level.round != 0 && network.is_valid() && soldier && soldier->state.style != level.style && tick % 30 == 0)
                network->send(net::Channel::Reliable, write_style(level.style));
        }
        return;
    }

    std::uint32_t tick = 0;
    if (auto state = sys.resource<ecs::EngineState>(); state.is_valid())
        tick = static_cast<std::uint32_t>(state->tick);
    for (auto [entity, soldier, transform, body, input, weapon, stance, health] :
        sys.query<Soldier, ecs::Transform, physics::RigidBody3D, input::PlayerInput, Weapon, Stance, Health>()) {
        if (entity != level.player)
            believe(level, soldier, static_cast<std::uint32_t>(input.tick), transform);
        SoldierState& state = soldier.state;
        if (entity == level.player) {
            state.style = level.style;
            if (weapon.loadout != level.style.loadout)
                equip(weapon, health, level.style.loadout);
        }
        float const speed = glm::length(glm::vec2(body.linear_velocity));
        state.round = level.round;
        state.input_tick = static_cast<std::uint32_t>(input.tick);
        state.position = transform.get_local_position();
        state.yaw = input.axes[controls::kYawAxis];
        state.pitch = input.axes[controls::kPitchAxis];
        state.crouch = stance.crouch;
        state.lean = stance.lean;
        state.health = health.left;
        state.ammo = static_cast<std::uint8_t>(std::clamp(weapon.ammo, 0, 255));
        state.spare = static_cast<std::uint8_t>(std::clamp(weapon.spare, 0, 255));
        state.slot = static_cast<std::uint8_t>(weapon.slot);
        state.charges = static_cast<std::uint8_t>(std::clamp(weapon.charges, 0, 255));
        state.pace = speed > kSprinting ? 3 : speed > 250.0f ? 2 : speed > 30.0f ? 1 : 0;
        if (state.pace > 0) {
            float const turned = std::atan2(body.linear_velocity.y, body.linear_velocity.x) - state.yaw;
            state.way = static_cast<std::uint8_t>(static_cast<int>(std::lround(turned / glm::radians(45.0f))) & 7);
        }
        state.aim = weapon.aim;
        state.reloading = weapon.reloading > 0.0f;
        state.in_the_air = !stance.grounded;
        state.stealth = static_cast<std::uint8_t>(soldier.stealth);
        state.can_take_down = soldier.can_take_down;
        state.notice = soldier.notice;
        state.notices = soldier.notices;
        state.hits = soldier.hits;
        state.hurt_from = health.from;
        if (level.mode == net::Mode::Server) {
            // As the others will have it.
            soldier.past.push_back({ tick, state.position, stance_of(state) });
            if (soldier.past.size() > Soldier::kPast)
                soldier.past.pop_front();
        }
    }
    for (auto [entity, mission] : sys.query<Mission>()) {
        mission.round = level.round;
        mission.seed = level.seed;
        mission.time = level.time;
        mission.targets = level.targets;
        mission.targets_down = level.targets_down;
        mission.shots = level.shots;
        mission.shots_hit = level.shots_hit;
        mission.lost = level.lost;
    }
    auto network = sys.resource<net::Network>();
    if (level.mode == net::Mode::Server && network.is_valid()) {
        for (net::Bytes const& message : write_effects(level.effects))
            network->send(net::Channel::Unreliable, message);
        for (Broken const& broken : level.broken)
            for (net::Bytes const& message : write_broken(broken))
                network->send(net::Channel::Reliable, message);
    }
    level.effects.clear();
    level.broken.clear();
}

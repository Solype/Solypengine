#include "PlayerHitSystem.hpp"
#include "EnemyDeathSystem.hpp"
#include "HudSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kBlinkPeriod = 0.15f;
// Online, a player brought to 0 starts again where it first appeared,
// untouchable this long.
constexpr float kRespawnInvulnerability = 3.0f;
}

void PlayerHitSystem::setup(ecs::SystemSetup& setup)
{
    // After the physics: it reads the contacts of this tick's step, and an
    // event alone doesn't order two systems.
    setup.after<PhysicsSystem3D>().after<EnemyDeathSystem>().after<HudSystem>();
}

void PlayerHitSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid())
        return;
    auto &owners = sys_con.components<net::Owner>();

    if (flow->world_running()) {
        for (auto [entity, health] : sys_con.query<bullethell::Health>())
            if (health.invulnerable_timer > 0.0f)
                health.invulnerable_timer = std::max(0.0f, health.invulnerable_timer - dt);
    }

    // Hits on the players this process simulates (a client has no
    // contacts with them: their health comes from the server).
    auto events = sys_con.event<physics::Contact3DEvent>();
    if (events.is_valid() && flow->world_running()) {
        for (auto const& hit : events->read()) {
            for (auto const& [player, other] : { std::pair{ hit.entity_a, hit.entity_b }, std::pair{ hit.entity_b, hit.entity_a } }) {
                auto &health = sys_con.get<bullethell::Health>(player);
                if (!health || !sys_con.get<bullethell::PlayerAvatar>(player) || !sys_con.get<physics::RigidBody3D>(player))
                    continue;

                bool const is_bullet = static_cast<bool>(sys_con.get<bullethell::EnemyBullet>(other));
                // A dying enemy's corpse doesn't hurt (it's moved off the
                // players' channels, but may still report the frame it died).
                bool const is_live_enemy = sys_con.get<bullethell::Enemy>(other) && !sys_con.get<bullethell::Dying>(other);
                if (!is_bullet && !is_live_enemy)
                    continue;

                // Used up even when it lands during invulnerability — it
                // hit something, it shouldn't fly on through.
                if (is_bullet)
                    command.delete_entity(other);

                if (health->invulnerable_timer > 0.0f || health->current <= 0)
                    continue;

                health->current -= 1;
                health->invulnerable_timer = bullethell::kInvulnerabilityDuration;
                if (health->current > 0)
                    continue;

                if (!flow->online) {
                    // Solo: the run is over.
                    health->current = 0;
                    flow->phase = bullethell::Phase::GameOver;
                    flow->selected = 0;
                    continue;
                }
                // Online, the others play on: back at the start, healed.
                net::ClientId const owner = owners.contains(player) ? owners[player]->client : 0;
                health->current = health->max;
                health->invulnerable_timer = kRespawnInvulnerability;
                if (auto &transform = sys_con.get<ecs::Transform>(player))
                    transform->set_local_position(bullethell::spawn_point(owner));
                if (auto &body = sys_con.get<physics::RigidBody3D>(player))
                    body->linear_velocity = glm::vec3 { 0.0f };
            }
        }
    }

    // Every player blinks while invulnerable (alternating white / its
    // color every half period), its color otherwise. A client does it too,
    // from the replicated timer.
    for (auto [entity, avatar, health, cuboid] : sys_con.query<bullethell::PlayerAvatar, bullethell::Health, components3d::Cuboid>()) {
        net::ClientId const owner = owners.contains(entity) ? owners[entity]->client : 0;
        bool const flash = health.invulnerable_timer > 0.0f
            && std::fmod(health.invulnerable_timer, kBlinkPeriod) > kBlinkPeriod * 0.5f;
        cuboid.color = flash ? renderer::Color::White : bullethell::player_color(owner);
    }
}

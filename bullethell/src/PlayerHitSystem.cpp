#include "PlayerHitSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kBlinkPeriod = 0.15f;
}

PlayerHitSystem::PlayerHitSystem(ecs::entity player)
    : _player(player)
{
}

void PlayerHitSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid() || flow->phase != bullethell::Phase::Playing)
        return;

    auto &health = sys_con.get<bullethell::Health>(_player);
    if (!health)
        return;

    if (health->invulnerable_timer > 0.0f)
        health->invulnerable_timer = std::max(0.0f, health->invulnerable_timer - dt);

    auto events = sys_con.event<physics::CollisionEvent>();
    if (events.is_valid()) {
        for (auto const& hit : events->read()) {
            if (hit.entity_a != _player && hit.entity_b != _player)
                continue;
            ecs::entity const other = (hit.entity_a == _player) ? hit.entity_b : hit.entity_a;

            bool const is_bullet = static_cast<bool>(sys_con.get<bullethell::EnemyBullet>(other));
            // A dying enemy keeps its collider until the end of the frame
            // it was killed in (removal is deferred) — its corpse doesn't
            // hurt.
            bool const is_live_enemy = sys_con.get<bullethell::Enemy>(other) && !sys_con.get<bullethell::Dying>(other);
            if (!is_bullet && !is_live_enemy)
                continue;

            // Used up even when it lands during invulnerability — it hit
            // something, it shouldn't fly on through.
            if (is_bullet)
                command.delete_entity(other);

            if (health->invulnerable_timer > 0.0f)
                continue;

            health->current -= 1;
            health->invulnerable_timer = bullethell::kInvulnerabilityDuration;

            if (health->current <= 0) {
                health->current = 0;
                flow->phase = bullethell::Phase::GameOver;
                flow->selected = 0;
                break;
            }
        }
    }

    // Blink while invulnerable (alternating white / normal color every
    // half period), normal color otherwise.
    if (auto &cuboid = sys_con.get<components3d::Cuboid>(_player)) {
        bool const flash = health->invulnerable_timer > 0.0f
            && std::fmod(health->invulnerable_timer, kBlinkPeriod) > kBlinkPeriod * 0.5f;
        cuboid->color = flash ? renderer::Color::White : bullethell::kPlayerColor;
    }
}

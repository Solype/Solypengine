#include "ScoreSystem.hpp"
#include "ecs/Command.hpp"
#include <array>
#include <string>

namespace {

// Where the target teleports to after being caught — cycling through a
// few fixed spots keeps this deterministic, no <random> needed for a
// demo this small.
constexpr std::array<glm::vec2, 5> kTargetSpots{{
    {150.f, -80.f}, {-180.f, 60.f}, {200.f, 120.f}, {-120.f, -140.f}, {0.f, 160.f},
}};

}

ScoreSystem::ScoreSystem(ecs::entity player, ecs::entity target, ecs::entity beep, ecs::entity score_text)
    : _player(player), _target(target), _beep(beep), _score_text(score_text)
{
}

void ScoreSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto score = sys_con.resource<game::Score>();
    auto events = sys_con.event<physics::CollisionEvent>();

    if (score.is_valid() && events.is_valid()) {
        for (auto const& hit : events->read()) {
            bool is_player_and_target = (hit.entity_a == _player && hit.entity_b == _target)
                || (hit.entity_a == _target && hit.entity_b == _player);
            if (!is_player_and_target)
                continue;

            score->value += 1;

            auto &target_transform = sys_con.get<ecs::Transform>(_target);
            if (target_transform) {
                glm::vec2 spot = kTargetSpots[score->value % kTargetSpots.size()];
                target_transform->set_local_position({spot.x, spot.y, 0.f});
            }

            auto &beep_source = sys_con.get<audio::AudioSource>(_beep);
            if (beep_source)
                beep_source->play_requested = true;
        }
    }

    if (!score.is_valid() || score->value == _last_displayed_score)
        return;

    auto &text = sys_con.get<components2d::Text>(_score_text);
    if (text) {
        text->content = "Score: " + std::to_string(score->value);
        _last_displayed_score = score->value;
    }
}

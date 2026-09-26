#pragma once

#include "Score.hpp"
#include "components/AudioSource.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Event.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "physics/CollisionEvent.hpp"

// Reads the collision events CollisionSystem (engine-native) publishes
// each frame: on a hit between the player and the target, bumps the
// score, teleports the target somewhere else (so the same overlap can't
// score twice in a row), and asks the beep entity to play — then keeps
// the score text in sync with the current value.
class ScoreSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, audio::AudioSource, components2d::Text>,
    ecs::Resources<game::Score>,
    ecs::Events<physics::CollisionEvent>
> {
public:
    ScoreSystem(ecs::entity player, ecs::entity target, ecs::entity beep, ecs::entity score_text);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    ecs::entity _target;
    ecs::entity _beep;
    ecs::entity _score_text;

    // The text only actually needs rebuilding on the frame the score
    // changes — this skips the string concatenation (and the heap
    // allocation it'd cost once the content outgrows small-string
    // optimization) on every other frame. -1 so the very first frame
    // (score starts at 0) still writes it once.
    int _last_displayed_score = -1;
};

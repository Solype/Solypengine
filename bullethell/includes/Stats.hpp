#pragma once

#include "ecs/Declare.hpp"
#include <cstdint>

namespace bullethell {

// The run's two scores — a resource, so any system can read/write it
// through Resource<T>::operator->. Where the game is (menu, playing, ...)
// lives in GameFlow.
struct Stats {
    float survived_time = 0.0f;
    int kills = 0;
};

// Component, replicated, on one entity the server makes: what a client
// shows of the shared run (the scores, night or day, whether robots are
// dropping in, the dungeon).
COMPONENT(ArenaState) {
    READ_ONLY_FIELD(float, survived_time, 0.0f)
    READ_ONLY_FIELD(int, kills, 0)
    READ_ONLY_FIELD(bool, night, false)
    READ_ONLY_FIELD(bool, auto_spawn, false)
    READ_ONLY_FIELD(std::uint32_t, dungeon_seed, 0)
};

}

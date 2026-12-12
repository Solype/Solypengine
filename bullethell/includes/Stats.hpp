#pragma once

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
// dropping in).
struct ArenaState {
    float survived_time = 0.0f;
    int kills = 0;
    bool night = false;
    bool auto_spawn = false;
};

}

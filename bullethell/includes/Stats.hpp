#pragma once

namespace bullethell {

// The run's two scores — a resource, so any system can read/write it
// through Resource<T>::operator->. Where the game is (menu, playing, ...)
// lives in GameFlow.
struct Stats {
    float survived_time = 0.0f;
    int kills = 0;
};

}

#pragma once

namespace bullethell {

// The run's two scores, plus the flag every other system checks to freeze
// once the player dies — a resource, so any system can read/write it
// through Resource<T>::operator->.
struct Stats {
    float survived_time = 0.0f;
    int kills = 0;
    bool game_over = false;
};

}

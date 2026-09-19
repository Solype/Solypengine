#pragma once

#include <string>

namespace audio {

// Streamed, loopable background music (distinct from AudioSource because
// it needs different backend handling — decoded incrementally from disk,
// not loaded whole into memory). Set play_requested/stop_requested to
// drive playback; is_playing is maintained by the backend so game code can
// query state without duplicating it.
struct MusicSource {
    std::string path;
    bool play_requested = false;
    bool stop_requested = false;
    bool looping = true;
    bool is_playing = false;
};

}

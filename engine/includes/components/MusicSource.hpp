#pragma once

#include "graphics/RenderId.hpp"

namespace audio {

// Streamed, loopable background music (distinct from AudioSource because
// it needs different backend handling — decoded incrementally from disk,
// not loaded whole into memory). `music` is an AssetId registered via the
// assets::AssetStore resource. Set play_requested/stop_requested to drive
// playback; is_playing is maintained by the backend so game code can query
// state without duplicating it.
struct MusicSource {
    renderer::AssetId music{0};
    bool play_requested = false;
    bool stop_requested = false;
    bool looping = true;
    bool is_playing = false;
};

}

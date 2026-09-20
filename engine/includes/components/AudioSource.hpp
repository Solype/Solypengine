#pragma once

#include "graphics/RenderId.hpp"

namespace audio {

// One-shot sound effect. `sound` is an AssetId registered via the
// assets::AssetStore resource (0 = invalid/none). Set play_requested to
// true (from any system with write access) to ask the backend to play it;
// the backend resets it to false once handled. An invalid/unregistered
// sound plays the backend's built-in test sound instead (see
// RaylibAudioSystem), which is what the engine's own demo/test code uses.
struct AudioSource {
    renderer::AssetId sound{0};
    bool play_requested = false;
};

}

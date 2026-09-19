#pragma once

#include <string>

namespace audio {

// One-shot sound effect. Set play_requested to true (from any system with
// write access) to ask the backend to play `path` — loaded and cached by
// the backend on first use, so repeated triggers don't reload the file.
// An empty path plays the backend's built-in test sound instead (see
// RaylibAudioSystem), which is what the engine's own demo/test code uses.
struct AudioSource {
    std::string path;
    bool play_requested = false;
};

}

#pragma once

#include "graphics/RenderId.hpp"

namespace audio {

// How a sound fades between its two distances.
enum class Rolloff {
    Natural, // half as loud each time the distance doubles, then nothing
    Linear,
};

// How a sound is played.
struct Playback {
    float volume = 1.0f;
    float pitch = 1.0f; // 2: twice as fast, an octave up
    // Heard from where it is, see AudioListener. Off: the same everywhere
    // (an interface, the player's own weapon).
    bool spatial = false;
    // As loud as it gets up to min_distance, silent from max_distance on.
    float min_distance = 40.0f;
    float max_distance = 1000.0f;
    Rolloff rolloff = Rolloff::Natural;
    // What stands in between, for the game to say (a raycast): 0 nothing,
    // 1 not heard at all. Quieter, and duller.
    float occlusion = 0.0f;
};

// Sounds coming from an entity. `sound` is an assets::SoundAsset's id; one
// that isn't there plays a test beep instead. Mono files are best for a
// spatial sound.
//
// Set play_requested from any system: the sound starts at the next frame and
// follows the entity, over those it plays already. Two in the same tick, or
// one that outlives its entity (an explosion): SoundQueue.
struct AudioSource {
    renderer::AssetId sound{0};
    bool play_requested = false;
    // Silences all it plays.
    bool stop_requested = false;
    // Over and over, until stop_requested. Only one at a time.
    bool looping = false;
    Playback playback;
    // Filled by the engine: something is playing, or looping even if it is
    // too far to be heard.
    bool is_playing = false;
};

// The ears: on the player, or on its camera. Its x axis points to the right.
// Without one, the camera drawn on screen listens; without a 3D camera
// either, spatial sounds are heard as the others.
struct AudioListener {
    // Of everything heard but the music.
    float volume = 1.0f;
};

}

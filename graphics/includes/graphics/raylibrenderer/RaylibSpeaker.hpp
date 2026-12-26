#pragma once

#include "audio/Mixer.hpp"
#include <optional>
#include <raylib.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace renderer {

// audio::Mixer's voices, on raylib. A sound played once is an alias of the
// loaded one: as many at a time as wanted. raylib has no looping sound, and
// playing one again once over leaves a gap: those are streams, fed from the
// samples.
class RaylibSpeaker : public audio::Speaker {
public:
    // The audio device must be open, until clear().
    void add(AssetId id, std::string const& path);
    void clear();

    std::optional<int> start(AssetId sound, bool looping) override;
    void set(int voice, audio::Heard const& heard, float pitch) override;
    // Feeds a looping one too.
    bool finished(int voice) override;
    void stop(int voice) override;

private:
    struct Loaded {
        std::string path;
        Sound sound{};
        // Read the first time it loops.
        Wave wave{};
        bool wave_read = false;
    };
    struct Voice {
        Sound alias{};
        AudioStream stream{};
        Wave const *loop = nullptr; // a Loaded's, or null
        unsigned int at = 0;        // the next of its frames
        std::optional<std::size_t> filter; // once muffled
    };

    void feed(Voice& voice);
    void muffle(Voice& voice, float cutoff);
    // What an unknown sound plays.
    Loaded& beep();

    std::unordered_map<AssetId, Loaded> _sounds;
    std::unordered_map<int, Voice> _voices;
    int _next_voice = 0;
    // The sound card's, 0 before the first sound: it has the limiter from then.
    unsigned int _rate = 0;
    std::vector<float> _frames;
};

}

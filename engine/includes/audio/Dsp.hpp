#pragma once

#include <array>
#include <cstddef>

// What a renderer's Speaker does to the samples, two sides one after the
// other, on the sound card's thread: nothing here allocates or waits.
namespace audio {

// Without what is over `cutoff` Hz, 12 dB less for each octave.
class LowPass {
public:
    void set(float cutoff, float rate);
    void process(float *samples, std::size_t frames);
    // Another sound: nothing left of the last one.
    void reset() { _held = {}; }

private:
    float _part = 1.0f;
    std::array<std::array<float, 2>, 2> _held{};
};

// Turns down what is louder than the ceiling, for as long as it is, instead of
// cutting its peaks off: many sounds at once don't crackle. What is quieter
// goes through unchanged, 1.5 ms late.
class Limiter {
public:
    explicit Limiter(float ceiling = 0.9f) : _ceiling(ceiling) {}
    void process(float *samples, std::size_t frames, float rate);

private:
    // Seen coming that many frames ahead.
    static constexpr std::size_t kAhead = 64;

    float _ceiling;
    float _peak = 0.0f;
    float _gain = 1.0f;
    std::size_t _at = 0;
    std::array<std::array<float, 2>, kAhead> _late{};
};

}

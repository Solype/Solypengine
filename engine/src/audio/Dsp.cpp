#include "audio/Dsp.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace audio {

void LowPass::set(float cutoff, float rate)
{
    _part = 1.0f - std::exp(-2.0f * std::numbers::pi_v<float> * std::max(cutoff, 1.0f) / rate);
}

void LowPass::process(float *samples, std::size_t frames)
{
    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t side = 0; side < 2; ++side) {
            float& sample = samples[i * 2 + side];
            for (auto& held : _held) {
                held[side] += (sample - held[side]) * _part;
                sample = held[side];
            }
        }
}

void Limiter::process(float *samples, std::size_t frames, float rate)
{
    // Down before the peak comes out; back up in about a fifth of a second.
    constexpr float kDown = 6.0f / static_cast<float>(kAhead);
    float const kept = std::exp(-1.0f / (0.2f * rate));
    for (std::size_t i = 0; i < frames; ++i) {
        float *const now = samples + i * 2;
        _peak = std::max({ _peak * kept, std::abs(now[0]), std::abs(now[1]) });
        float const wanted = _peak > _ceiling ? _ceiling / _peak : 1.0f;
        _gain = wanted < _gain ? _gain + (wanted - _gain) * kDown : wanted;
        auto& late = _late[_at];
        _at = (_at + 1) % kAhead;
        for (std::size_t side = 0; side < 2; ++side)
            now[side] = std::clamp(std::exchange(late[side], now[side]) * _gain, -1.0f, 1.0f);
    }
}

}

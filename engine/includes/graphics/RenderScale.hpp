#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace renderer {

// How large to draw the 3D so that the graphics card holds Environment::render_fps:
// smaller as soon as it is late, larger again once it would hold that too. By steps,
// far enough apart that it doesn't change all the time.
class RenderScale {
public:
    static constexpr std::array<float, 6> kSteps{ 1.0f, 0.9f, 0.8f, 0.7f, 0.6f, 0.5f };

    // After each frame: how long the card took for it, in ms, and how long ago the last
    // one was, in seconds. What to multiply the size by from now on, never under `least`.
    float follow(float card_ms, float seconds, float fps, float least = 0.0f)
    {
        while (_step > 0 && now() < least)
            go(_step - 1);
        auto const allowed = [least](std::size_t step) { return step < kSteps.size() && kSteps[step] >= least; };
        float const room = 1000.0f / std::max(fps, 1.0f) * kPart;
        _since_up += seconds;
        // Those on their way when it changed are of the size before.
        if (_skip > 0) {
            --_skip;
            return now();
        }
        _sum += card_ms;
        _time += seconds;
        ++_frames;
        if (_time < kWindow || _frames < 4)
            return now();
        float const took = _sum / static_cast<float>(_frames), lasted = _time;
        _sum = _time = 0.0f;
        _frames = 0;
        if (took > room) {
            _calm = 0.0f;
            if (++_late < 2 || !allowed(_step + 1))
                return now();
            // It can't have been the one above: longer before trying it again.
            _patience = _since_up < 5.0f ? std::min(_patience * 2.0f, 32.0f) : 2.0f;
            std::size_t to = _step + 1;
            while (allowed(to + 1) && at(took, to, 1.0f) > room)
                ++to;
            go(to);
            return now();
        }
        _late = 0;
        _calm = _step > 0 && at(took, _step - 1, 0.5f) < room * 0.95f ? _calm + lasted : 0.0f;
        if (_calm >= _patience) {
            go(_step - 1);
            _since_up = 0.0f;
        }
        return now();
    }

    float now() const { return kSteps[_step]; }
    void reset() { *this = RenderScale{}; }

private:
    // Of the time there is for a frame: the rest is for what isn't the same every time.
    static constexpr float kPart = 0.9f;
    static constexpr float kWindow = 0.25f; // seconds looked at together

    // How long it would take at another step, if that part of it went with the number of
    // pixels. The shadows, for one, don't: half, to go up, and it comes back if it was more.
    float at(float took, std::size_t step, float part) const
    {
        float const ratio = kSteps[step] / kSteps[_step];
        return took * (1.0f - part + part * ratio * ratio);
    }
    void go(std::size_t step)
    {
        _step = step;
        _skip = 5;
        _late = 0;
        _calm = 0.0f;
    }

    std::size_t _step = 0;
    int _skip = 0, _frames = 0, _late = 0;
    float _sum = 0.0f, _time = 0.0f, _calm = 0.0f, _patience = 2.0f, _since_up = 1000.0f;
};

}

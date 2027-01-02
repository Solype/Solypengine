#pragma once

#include <array>
#include <cstddef>
#include <optional>

namespace renderer {

// How long the graphics card itself takes to draw a frame, whatever the processor does
// meanwhile. Known a few frames later, never waited for. Render thread only, while the
// window exists.
class CardClock {
public:
    // Around what is measured. Nothing where the driver can't.
    void start();
    void stop();
    // In ms, of a frame not given yet.
    std::optional<float> take();
    void shutdown();

private:
    bool ready();

    std::array<unsigned int, 6> _queries{};
    std::array<bool, 6> _waiting{};
    std::size_t _next = 0, _oldest = 0;
    bool _asked = false, _able = false, _running = false;
};

}

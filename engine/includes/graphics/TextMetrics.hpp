#pragma once

#include "components/components2d.hpp"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>

namespace renderer {

// About what a common font takes: without a renderer, there is none.
inline glm::vec2 estimate_text(components2d::Text const& text)
{
    int longest = 0;
    int line = 0;
    int lines = 1;
    for (char const c : text.content) {
        if (c == '\n') {
            ++lines;
            line = 0;
        } else if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) { // not a character's next bytes
            longest = std::max(longest, ++line);
        }
    }
    return glm::vec2(static_cast<float>(longest) * 0.5f, static_cast<float>(lines)) * text.size;
}

// Resource: how much room a text takes once drawn, in pixels. The renderer
// replaces `measure` with its own fonts' before the first frame.
struct TextMetrics {
    std::function<glm::vec2(components2d::Text const& text)> measure = estimate_text;
    // Another one each time the same text may take another room (a font just
    // loaded): what was measured before is to be measured again.
    std::uint64_t version = 0;
};

}

#pragma once

#include "ecs/Registry.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

namespace ui {

// The plugin's two halves, one per system. What can be chosen is found by
// layout(), where it is really drawn; input() uses it on the next frame.
class Interface {
public:
    // Update: texts, colors, then every box's place, in a window of
    // `window` pixels.
    void layout(ecs::registry& reg, glm::vec2 window);
    // Input: the mouse, the keyboard, what is typed.
    void input(ecs::registry& reg);

    std::optional<ecs::entity> selected() const;

private:
    // A Button or a Field of the screen in front.
    struct Target {
        ecs::entity entity;
        // Entities' numbers are given again when a scene closes: with its
        // scene's, it's the same one or it's gone.
        std::uint32_t scene;
        bool is_field;
        glm::vec2 position;
        glm::vec2 size;
        int layer;
    };

    void choose(ecs::registry& reg, Target const& target) const;
    // The one that gets what is typed.
    std::optional<ecs::entity> typing() const;

    std::vector<Target> _targets; // from top to bottom
    std::optional<std::size_t> _selected; // of _targets
    glm::vec2 _cursor{ -1.0f, -1.0f };
};

}

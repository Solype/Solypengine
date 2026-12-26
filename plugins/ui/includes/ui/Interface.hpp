#pragma once

#include "ecs/Registry.hpp"
#include "graphics/RenderId.hpp"
#include "input/KeyCode.hpp"
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ui {

// The plugin's two halves, one per system. What can be chosen is found by
// layout(), where it is really drawn; input() uses it on the next frame.
class Interface {
public:
    // Update: texts, every box's place, then colors, in a window of `window`
    // pixels. What is hidden costs next to nothing.
    // `dt`: seconds since the last one, real ones; without it, what moves or
    // fades is at its end at once. `editing`: a When hides nothing.
    void layout(ecs::registry& reg, glm::vec2 window, float dt = -1.0f, bool editing = false);
    // Input: the mouse, the keyboard, a gamepad, what is typed. `dt`: for the
    // keys held down.
    void input(ecs::registry& reg, float dt = 0.0f);

    std::optional<ecs::entity> selected() const;

private:
    struct Rect {
        glm::vec2 low{ 0.0f };
        glm::vec2 high{ 0.0f };
        bool holds(glm::vec2 point) const { return point.x >= low.x && point.y >= low.y && point.x < high.x && point.y < high.y; }
    };
    // A box, for one frame.
    struct Node {
        ecs::entity entity{ 0, 0 };
        std::size_t parent = kNone; // of _nodes
        bool seen = false;          // reached from the window
        bool visible = false;
        // Of a visible one only. Its children, in _kids.
        std::size_t first_kid = 0;
        std::size_t kids = 0;
        glm::vec2 text{ 0.0f };   // the room its text takes
        glm::vec2 wanted{ 0.0f }; // without what its parent decides
        glm::vec2 size{ 0.0f };
        glm::vec2 position{ 0.0f };
        glm::vec2 point{ 0.0f }; // the entity's own position, in the window's pixels
        float ratio = 1.0f;      // of its width: a Bar's
        float opacity = 1.0f;
        int layer = 0;
        std::optional<Rect> clip; // in the window's pixels
        std::size_t root = kNone;
        std::size_t button = kNone; // the nearest Button around, or itself
        std::size_t scroll = kNone; // the nearest Scroll around
        bool chosen_in = false;     // what is selected is in it
    };
    static constexpr std::size_t kNone = ~std::size_t(0);

    // A Button or a Field of the screen in front.
    struct Target {
        ecs::entity entity;
        bool is_field;
        bool keyboard;
        glm::vec2 position;
        glm::vec2 size;
        int layer;
        ecs::entity root;
        // The part of it that shows.
        Rect shown;
        std::optional<ecs::entity> scroll;
        // Of a Slider.
        std::optional<Rect> track;
    };
    struct ScrollArea {
        ecs::entity entity;
        Rect view;
        std::optional<Rect> bar;
        float scale; // of its pixels
    };
    // The room a text took last time, and what it was.
    struct Measured {
        std::string text;
        renderer::AssetId font{ 0 };
        float size = 0.0f;
        float width = 0.0f; // it was not to be wider than that, 0: any
        std::uint64_t version = ~std::uint64_t(0);
        // Of a Label that wraps: all of it, then its lines.
        std::string whole;
        std::string laid;
        glm::vec2 room{ 0.0f };
    };
    struct Tree; // of a frame, see Interface.cpp

    // The three parts of input().
    void forget_gone(ecs::registry& reg);
    void read_mouse(ecs::registry& reg);
    void read_keys(ecs::registry& reg, float dt);
    void find_targets(ecs::registry& reg);
    void paint(ecs::registry& reg, float dt);
    void choose(ecs::registry& reg, std::size_t target);
    // A key, or what stands for it on a gamepad.
    void press(ecs::registry& reg, input::KeyCode key);
    void go(ecs::registry& reg, glm::vec2 way);
    void select(ecs::registry& reg, std::size_t target);
    void slide(ecs::registry& reg, Target const& target, float share) const;
    void scroll(ecs::registry& reg, ecs::entity entity, float by) const;
    // The one the keyboard moves.
    ScrollArea const *scroll_in_use() const;
    void send(ecs::registry& reg, std::string const& action, ecs::entity from) const;
    // The one that gets what is typed.
    std::optional<ecs::entity> typing() const;

    // Of this frame, kept for their storage.
    std::vector<Node> _nodes;
    std::vector<std::size_t> _kids;
    std::vector<std::size_t> _order;   // the visible ones, parents first
    std::vector<std::size_t> _node_of; // by entity
    std::vector<std::size_t> _next, _first; // the children of each, then of the window

    std::unordered_map<std::size_t, Measured> _measured; // by entity
    std::vector<Target> _targets;          // from top to bottom
    std::optional<std::size_t> _selected;  // of _targets
    std::optional<std::size_t> _over;      // the same, under the mouse
    // What was selected last in each screen, by its outermost box.
    std::unordered_map<std::size_t, ecs::entity> _last;
    std::vector<ScrollArea> _scrolls; // of the screen in front
    std::optional<std::pair<std::string, ecs::entity>> _back;
    glm::vec2 _cursor{ -1.0f, -1.0f };
    // Held by the mouse: a button, a slider, a scroll's bar.
    std::optional<ecs::entity> _pressed;
    std::optional<ecs::entity> _pulled;
    float _pulled_from = 0.0f;
    std::optional<input::KeyCode> _held;
    float _held_for = 0.0f;
    bool _shift = false;
};

}

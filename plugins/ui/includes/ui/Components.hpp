#pragma once

#include "ecs/Entity.hpp"
#include "graphics/Color.hpp"
#include <glm/glm.hpp>
#include <string>

// What a screen is made of, to be put together in the editor and saved in a
// scene. An entity with a Box is placed by the plugin: within its parent's
// (GlobalTransform::_parent), or the whole window. The same entity says what
// is drawn there, with one of the usual 2D components: a Rect (as big as the
// box), a Text, a Circle. A text on a rectangle: two entities, one in the
// other.
//
// Its Transform, Visibility and Layer, its Rect's size and its Circle's
// radius are written by the plugin, and added when missing.
namespace ui {

struct Box {
    // How wide, or tall, it is: as its content (a text, children) with
    // `padding` around, `size` in pixels, or `size` in % of its parent.
    enum class Size { Content, Pixels, Percent };

    // The point of its parent (0, 0: top left; 1, 1: bottom right) where its
    // own `pivot` goes, then moved by `offset` pixels. In a Stack, only
    // `offset` counts.
    glm::vec2 anchor{ 0.0f, 0.0f };
    glm::vec2 pivot{ 0.0f, 0.0f };
    glm::vec2 offset{ 0.0f, 0.0f };
    Size width = Size::Content;
    Size height = Size::Content;
    glm::vec2 size{ 100.0f, 100.0f };
    // Between its sides and its content, children included.
    glm::vec2 padding{ 0.0f, 0.0f };
    // Hidden, so are its children, and a Stack leaves no gap.
    bool visible = true;
    // Its place among its siblings in a Stack, the lowest first. The same:
    // as in the scene.
    int order = 0;
    // Drawn over its parent, and over what has a lower layer. On a screen's
    // outermost box: which screen is in front (only that one takes clicks).
    int layer = 0;

    // Where it is, in pixels from the window's top left. Computed.
    glm::vec2 rect_position{ 0.0f, 0.0f };
    glm::vec2 rect_size{ 0.0f, 0.0f };
};

// Lines its children up, in a column or a row.
struct Stack {
    enum class Direction { Column, Row };
    // Across the line: on the left (the top), in the middle, or on the right.
    enum class Align { Start, Center, End };
    Direction direction = Direction::Column;
    Align align = Align::Center;
    float spacing = 8.0f;
};

// Clicked, or chosen with the keyboard: its `action` goes to Clicks. Its Rect
// takes these colors, or its Text if it has none.
struct Button {
    std::string action;
    renderer::Color color = renderer::Color(0.10f, 0.12f, 0.18f, 0.85f);
    // Under the mouse, or selected with the keyboard.
    renderer::Color selected_color = renderer::Color(0.85f, 0.60f, 0.10f, 0.95f);
    bool enabled = true;
};

// Its Text, with the game's values (Values) in it: "Kills : {kills}".
// {time:1}: a number with one decimal.
struct Label {
    std::string text;
};

// Only as wide as a value says, from 0 (nothing) to 1 (all its width).
struct Bar {
    std::string value;
    // Its Rect's, when empty and when full.
    renderer::Color empty_color = renderer::Color(1.0f, 0.0f, 0.15f);
    renderer::Color full_color = renderer::Color(0.0f, 1.0f, 0.15f);
};

// A line typed by the player, into a value. The selected one gets the keys,
// the screen's first if none is. Its Text shows it.
struct Field {
    std::string value;
    // Sent to Clicks by Enter, as a Button's.
    std::string action;
    // Before what is typed.
    std::string prefix;
    int max_length = 64;
};

}

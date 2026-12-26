#pragma once

#include "ecs/Entity.hpp"
#include "graphics/Color.hpp"
#include <glm/glm.hpp>
#include <string>

// What a screen is made of, to be put together in the editor and saved in a
// scene. An entity with a Box is placed by the plugin: within its parent's
// (GlobalTransform::_parent), or the whole window. The same entity says what
// is drawn there, with one of the usual 2D components: a Rect (as big as the
// box, with a RectStyle or not), a Text, a Circle, a Sprite (as big as the box
// too). A text on a rectangle: two entities, one in the other.
//
// Its Transform, Visibility and Layer, its Rect's and its Sprite's size and its
// Circle's radius are written by the plugin, and added when missing. So are its
// Opacity and its Clip, when it needs them.
//
// Pixels: those of the reference window, if there is one (Scale, Scale.hpp).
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
    // Times the alpha of all there is in it.
    float opacity = 1.0f;

    // Where it is, in the window's own pixels, from its top left. Computed.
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
    // Off: only the mouse has it. The arrows of a Choice, whose row the
    // keyboard has.
    bool keyboard = true;
};

// What of a button takes other colors with it: the button itself, or what is in
// it. Its Rect's, or its Text's, or its Sprite's; instead of Button's own. In no
// button: `selected` while a Field or a Button in it is.
struct Highlight {
    renderer::Color color = renderer::Color::White;
    renderer::Color selected = renderer::Color::White;
    // While the mouse holds it down.
    renderer::Color pressed = renderer::Color::White;
    renderer::Color disabled = renderer::Color(1.0f, 1.0f, 1.0f, 0.35f);
    // Seconds from one to the other.
    float time = 0.1f;

    // What it is now. Computed.
    renderer::Color shown = renderer::Color::Transparent;
    bool known = false;
};

// On a Button: a value it turns on ("1") and off (""), then its action if it
// has one. What it looks like on or off: boxes with a When.
struct Toggle {
    std::string value;
};

// On a Button: a value it moves between two others, with Left and Right or the
// mouse, along its Track; along itself if it has none. What is filled: a Bar
// with the same value, min and max.
struct Slider {
    std::string value;
    float min = 0.0f;
    float max = 1.0f;
    // 0: by the mouse, anywhere; by the keyboard, a twentieth of it all.
    float step = 0.0f;
};
// In a Slider, at any depth: where the mouse takes it.
struct Track {};

// On a Button: something to choose among several, which the game knows. Left
// and Right send these to Clicks, choosing it sends `next`. What is chosen: a
// Label. Arrows to click: Buttons in it with the same actions, `keyboard` off.
struct Choice {
    std::string previous;
    std::string next;
};

// Its box is only visible while a value is there and not empty; or, when
// `equals` isn't empty, while it is that. For a screen, a tab, one line of it.
struct When {
    std::string value;
    std::string equals;
};

// On a screen, any box of it: what Escape sends to Clicks, or East of a gamepad.
struct Back {
    std::string action;
};

// Each time its box becomes visible, it comes from `from` pixels away, fading
// in.
struct Appear {
    glm::vec2 from{ 0.0f, 16.0f };
    float time = 0.18f;
    // Before that: one after the other.
    float delay = 0.0f;

    // For how long it has been there, in seconds. Computed.
    float since = 0.0f;
};

// Shows a part of what is in it, taller than itself: the rest is cut, and comes
// with the wheel, Page Up and Down, a ScrollBar, or what is selected in it.
// Usually a column (Stack), with a height of its own (Pixels, Percent).
struct Scroll {
    // How far down it is, in pixels.
    float offset = 0.0f;
    // For a notch of the wheel.
    float step = 60.0f;
    // Going down by itself, in pixels a second, until the player touches it.
    // Then it starts from the top each time it becomes visible.
    float speed = 0.0f;

    // Where it is on its way to `offset`; how tall what is in it is, and what is
    // seen of it; whether the player took it. Computed.
    float shown = 0.0f;
    float content = 0.0f;
    float seen = 0.0f;
    bool held = false;
};
// Directly in a Scroll, over the rest: as tall as what is seen of the whole, and
// as far down; hidden when all is seen. Its box says where across, usually on
// the right. The mouse pulls it.
struct ScrollBar {
    float min_height = 24.0f;
};

// Its Text, with the game's values (Values) in it: "Kills : {kills}".
// {time:1}: a number with one decimal.
struct Label {
    std::string text;
    // On to the next line rather than wider than its box, which must have a
    // width of its own (Pixels, Percent).
    bool wrap = false;
};

// Only as wide as a value says, from `min` (nothing) to `max` (all its width).
struct Bar {
    std::string value;
    // Its Rect's, when empty and when full.
    renderer::Color empty_color = renderer::Color(1.0f, 0.0f, 0.15f);
    renderer::Color full_color = renderer::Color(0.0f, 1.0f, 0.15f);
    float min = 0.0f;
    float max = 1.0f;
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

#include "ui/Descriptions.hpp"
#include "ui/Components.hpp"

namespace ui {

void describe_components(ecs::registry& reg)
{
    constexpr float kHuge = 1.0e5f;

    reg.describe_component<Box>()
        .field("anchor", &Box::anchor).step(0.01f)
        .field("pivot", &Box::pivot).step(0.01f)
        .field("offset", &Box::offset).step(1.0f)
        .enumeration("width", &Box::width, { "Content", "Pixels", "Percent" })
        .enumeration("height", &Box::height, { "Content", "Pixels", "Percent" })
        .field("size", &Box::size).range(0.0f, kHuge).step(1.0f)
        .field("padding", &Box::padding).range(0.0f, kHuge).step(1.0f)
        .field("visible", &Box::visible)
        .field("order", &Box::order)
        .field("layer", &Box::layer)
        .read_only("rect_position", &Box::rect_position)
        .read_only("rect_size", &Box::rect_size);

    reg.describe_component<Stack>()
        .enumeration("direction", &Stack::direction, { "Column", "Row" })
        .enumeration("align", &Stack::align, { "Start", "Center", "End" })
        .field("spacing", &Stack::spacing).range(0.0f, kHuge).step(1.0f);

    reg.describe_component<Button>()
        .field("action", &Button::action)
        .field("color", &Button::color)
        .field("selected_color", &Button::selected_color)
        .field("enabled", &Button::enabled);

    reg.describe_component<Label>()
        .field("text", &Label::text);

    reg.describe_component<Bar>()
        .field("value", &Bar::value)
        .field("empty_color", &Bar::empty_color)
        .field("full_color", &Bar::full_color);

    reg.describe_component<Field>()
        .field("value", &Field::value)
        .field("action", &Field::action)
        .field("prefix", &Field::prefix)
        .field("max_length", &Field::max_length).range(0.0f, 4096.0f);
}

}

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
        .field("opacity", &Box::opacity).range(0.0f, 1.0f).step(0.01f)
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
        .field("enabled", &Button::enabled)
        .field("keyboard", &Button::keyboard);

    reg.describe_component<Highlight>()
        .field("color", &Highlight::color)
        .field("selected", &Highlight::selected)
        .field("pressed", &Highlight::pressed)
        .field("disabled", &Highlight::disabled)
        .field("time", &Highlight::time).range(0.0f, 10.0f).step(0.01f)
        .read_only("shown", &Highlight::shown);

    reg.describe_component<Toggle>()
        .field("value", &Toggle::value);

    reg.describe_component<Slider>()
        .field("value", &Slider::value)
        .field("min", &Slider::min).step(0.01f)
        .field("max", &Slider::max).step(0.01f)
        .field("step", &Slider::step).range(0.0f, kHuge).step(0.01f);

    reg.describe_component<Track>();

    reg.describe_component<Choice>()
        .field("previous", &Choice::previous)
        .field("next", &Choice::next);

    reg.describe_component<When>()
        .field("value", &When::value)
        .field("equals", &When::equals);

    reg.describe_component<Back>()
        .field("action", &Back::action);

    reg.describe_component<Appear>()
        .field("from", &Appear::from).step(1.0f)
        .field("time", &Appear::time).range(0.0f, 10.0f).step(0.01f)
        .field("delay", &Appear::delay).range(0.0f, 10.0f).step(0.01f);

    reg.describe_component<Scroll>()
        .field("offset", &Scroll::offset).range(0.0f, kHuge).step(1.0f)
        .field("step", &Scroll::step).range(0.0f, kHuge).step(1.0f)
        .field("speed", &Scroll::speed).range(0.0f, kHuge).step(1.0f)
        .read_only("content", &Scroll::content)
        .read_only("seen", &Scroll::seen);

    reg.describe_component<ScrollBar>()
        .field("min_height", &ScrollBar::min_height).range(0.0f, kHuge).step(1.0f);

    reg.describe_component<Label>()
        .field("text", &Label::text)
        .field("wrap", &Label::wrap);

    reg.describe_component<Bar>()
        .field("value", &Bar::value)
        .field("empty_color", &Bar::empty_color)
        .field("full_color", &Bar::full_color)
        .field("min", &Bar::min).step(0.01f)
        .field("max", &Bar::max).step(0.01f);

    reg.describe_component<Field>()
        .field("value", &Field::value)
        .field("action", &Field::action)
        .field("prefix", &Field::prefix)
        .field("max_length", &Field::max_length).range(0.0f, 4096.0f);
}

}

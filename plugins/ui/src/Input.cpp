#include "ui/Interface.hpp"
#include "Find.hpp"
#include "ecs/Event.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/InputEvents.hpp"
#include "ui/Components.hpp"
#include "ui/Values.hpp"
#include <algorithm>
#include <cmath>
#include <string>

// What the player does with the screens; where all is: Interface.cpp.
namespace ui {

namespace {

// Seconds a key is held before it counts again, then between two times.
constexpr float kFirstRepeat = 0.4f;
constexpr float kRepeat = 0.07f;

// In UTF-8.
void append(std::string& text, char32_t c)
{
    auto const byte = [&](char32_t bits) { text.push_back(static_cast<char>(bits)); };
    if (c < 0x80) {
        byte(c);
    } else if (c < 0x800) {
        byte(0xC0 | (c >> 6));
        byte(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        byte(0xE0 | (c >> 12));
        byte(0x80 | ((c >> 6) & 0x3F));
        byte(0x80 | (c & 0x3F));
    } else {
        byte(0xF0 | (c >> 18));
        byte(0x80 | ((c >> 12) & 0x3F));
        byte(0x80 | ((c >> 6) & 0x3F));
        byte(0x80 | (c & 0x3F));
    }
}

bool continues(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

void erase_last(std::string& text)
{
    while (!text.empty() && continues(text.back()))
        text.pop_back();
    if (!text.empty())
        text.pop_back();
}

int length(std::string const& text)
{
    return static_cast<int>(std::ranges::count_if(text, [](char c) { return !continues(c); }));
}

}

std::optional<ecs::entity> Interface::selected() const
{
    return _selected ? std::optional(_targets[*_selected].entity) : std::nullopt;
}

std::optional<ecs::entity> Interface::typing() const
{
    if (_selected && _targets[*_selected].is_field)
        return _targets[*_selected].entity;
    auto const first = std::ranges::find_if(_targets, &Target::is_field);
    return first == _targets.end() ? std::nullopt : std::optional(first->entity);
}

void Interface::send(ecs::registry& reg, std::string const& action, ecs::entity from) const
{
    if (!action.empty())
        reg.resource<Clicks>()->add({ action, from });
}

void Interface::choose(ecs::registry& reg, std::size_t index)
{
    Target const target = _targets[index];
    if (target.is_field) {
        send(reg, find<Field>(reg, target.entity)->action, target.entity);
        return;
    }
    if (auto const *toggle = find<Toggle>(reg, target.entity)) {
        auto values = reg.resource<Values>();
        values->set(toggle->value, values->text(toggle->value).empty() ? "1" : "");
    }
    if (auto const *choice = find<Choice>(reg, target.entity))
        send(reg, choice->next, target.entity);
    send(reg, find<Button>(reg, target.entity)->action, target.entity);
}

// `share` of the way from its min to its max.
void Interface::slide(ecs::registry& reg, Target const& target, float share) const
{
    Slider const *slider = find<Slider>(reg, target.entity);
    if (!slider)
        return;
    double const low = static_cast<double>(slider->min);
    double const high = static_cast<double>(slider->max);
    double value = low + (high - low) * static_cast<double>(std::clamp(share, 0.0f, 1.0f));
    if (slider->step > 0.0f)
        value = low + std::round((value - low) / static_cast<double>(slider->step)) * static_cast<double>(slider->step);
    reg.resource<Values>()->set(slider->value, std::clamp(value, std::min(low, high), std::max(low, high)));
}

void Interface::scroll(ecs::registry& reg, ecs::entity entity, float by) const
{
    if (Scroll *scroll = find<Scroll>(reg, entity)) {
        scroll->offset = std::clamp(scroll->offset + by, 0.0f, std::max(scroll->content - scroll->seen, 0.0f));
        scroll->held = true;
    }
}

Interface::ScrollArea const *Interface::scroll_in_use() const
{
    if (_selected && _targets[*_selected].scroll)
        for (ScrollArea const& area : _scrolls)
            if (area.entity == *_targets[*_selected].scroll)
                return &area;
    return _scrolls.empty() ? nullptr : &_scrolls.front();
}

// And in sight, if it is in a Scroll.
void Interface::select(ecs::registry& reg, std::size_t index)
{
    _selected = index;
    Target const& target = _targets[index];
    if (!target.scroll)
        return;
    for (ScrollArea const& area : _scrolls)
        if (area.entity == *target.scroll) {
            Scroll const& scroll = *find<Scroll>(reg, area.entity);
            // From where it will be, not from where it is on its way.
            float const late = (scroll.offset - scroll.shown) * area.scale;
            float const above = target.position.y - late - area.view.low.y;
            float const below = target.position.y - late + target.size.y - area.view.high.y;
            constexpr float kAround = 12.0f;
            if (above < kAround * area.scale)
                this->scroll(reg, area.entity, above / area.scale - kAround);
            else if (below > -kAround * area.scale)
                this->scroll(reg, area.entity, below / area.scale + kAround);
        }
}

// To the nearest one that way; when there is none, up and down go around, left
// and right to another row.
void Interface::go(ecs::registry& reg, glm::vec2 way)
{
    if (!_selected)
        return;
    Target const& from = _targets[*_selected];
    int const along = way.x != 0.0f ? 0 : 1;
    float const sign = way[along];
    auto const edge = [&](Target const& target, float side) { return target.position[along] + (side > 0.0f ? target.size[along] : 0.0f); };
    std::optional<std::size_t> best;
    std::optional<std::size_t> around;
    float least = 0.0f;
    float farthest = 0.0f;
    std::optional<std::size_t> aside;
    float least_aside = 0.0f;
    for (std::size_t i = 0; i < _targets.size(); ++i) {
        Target const& to = _targets[i];
        if (i == *_selected || !to.keyboard)
            continue;
        // How far apart they are across: nothing when one is over the other.
        int const across = 1 - along;
        float const apart = std::max({ to.position[across] - from.position[across] - from.size[across], from.position[across] - to.position[across] - to.size[across], 0.0f });
        float const gap = (edge(to, -sign) - edge(from, sign)) * sign;
        if (gap > -0.5f * std::min(from.size[along], to.size[along]) - 0.5f) {
            // In another row, a bit aside is still below; in the same, beside.
            float const cost = std::max(gap, 0.0f) + 2.0f * apart;
            if (along == 0 && apart > 0.0f) {
                if (gap >= 0.0f && (!aside || cost < least_aside)) {
                    aside = i;
                    least_aside = cost;
                }
                continue;
            }
            if (!best || cost < least) {
                best = i;
                least = cost;
            }
        } else if (along == 1 && (edge(from, -sign) - edge(to, sign)) * sign > -0.5f * std::min(from.size[along], to.size[along])) {
            float const back = -gap - 2.0f * apart;
            if (!around || back > farthest) {
                around = i;
                farthest = back;
            }
        }
    }
    if (best || around || aside) {
        select(reg, best ? *best : around ? *around : *aside);
        return;
    }
    // Alone there: what is to be read.
    if (ScrollArea const *area = scroll_in_use(); area && along == 1)
        scroll(reg, area->entity, sign * find<Scroll>(reg, area->entity)->step);
}

void Interface::press(ecs::registry& reg, input::KeyCode key)
{
    using input::KeyCode;
    if (key == KeyCode::Escape) {
        if (_back)
            send(reg, _back->first, _back->second);
        return;
    }
    if (key == KeyCode::PageUp || key == KeyCode::PageDown || key == KeyCode::Home || key == KeyCode::End) {
        if (ScrollArea const *area = scroll_in_use()) {
            Scroll const& scroll = *find<Scroll>(reg, area->entity);
            float const by = key == KeyCode::Home || key == KeyCode::End ? scroll.content : scroll.seen * 0.8f;
            this->scroll(reg, area->entity, key == KeyCode::PageUp || key == KeyCode::Home ? -by : by);
        }
        return;
    }
    if (!_selected) {
        if (ScrollArea const *area = scroll_in_use(); area && (key == KeyCode::Up || key == KeyCode::Down))
            scroll(reg, area->entity, find<Scroll>(reg, area->entity)->step * (key == KeyCode::Up ? -1.0f : 1.0f));
        return;
    }
    Target const target = _targets[*_selected];
    std::size_t const count = _targets.size();
    switch (key) {
        // Letters (by position: Z and S on AZERTY) go to the field.
        case KeyCode::W:
        case KeyCode::S:
            if (!typing())
                go(reg, { 0.0f, key == KeyCode::S ? 1.0f : -1.0f });
            break;
        case KeyCode::Up:
            go(reg, { 0.0f, -1.0f });
            break;
        case KeyCode::Down:
            go(reg, { 0.0f, 1.0f });
            break;
        case KeyCode::Left:
        case KeyCode::Right: {
            float const way = key == KeyCode::Right ? 1.0f : -1.0f;
            if (Slider const *slider = find<Slider>(reg, target.entity)) {
                float const wide = slider->max - slider->min;
                float const step = slider->step > 0.0f ? slider->step : wide * 0.05f;
                float const now = static_cast<float>(reg.resource<Values>()->number(slider->value));
                if (wide != 0.0f) {
                    slide(reg, target, (now + way * step - slider->min) / wide);
                    send(reg, find<Button>(reg, target.entity)->action, target.entity);
                }
            } else if (Choice const *choice = find<Choice>(reg, target.entity)) {
                send(reg, way > 0.0f ? choice->next : choice->previous, target.entity);
            } else if (find<Toggle>(reg, target.entity)) {
                choose(reg, *_selected);
            } else {
                go(reg, { way, 0.0f });
            }
            break;
        }
        case KeyCode::Tab:
            for (std::size_t i = 1; i < count; ++i)
                if (std::size_t const next = (*_selected + (_shift ? count - i : i)) % count; _targets[next].keyboard) {
                    select(reg, next);
                    break;
                }
            break;
        case KeyCode::Enter:
        case KeyCode::KpEnter:
            choose(reg, *_selected);
            break;
        default:
            break;
    }
}

void Interface::input(ecs::registry& reg, float dt)
{
    forget_gone(reg);
    read_mouse(reg);
    read_keys(reg, dt);
}

void Interface::forget_gone(ecs::registry& reg)
{
    // Scenes may have come and gone since layout().
    std::size_t const before = _targets.size();
    std::erase_if(_targets, [&](Target const& target) {
        return !reg.is_entity_valid(target.entity)
            || !(target.is_field ? find<Field>(reg, target.entity) != nullptr : find<Button>(reg, target.entity) != nullptr);
    });
    if (_targets.size() != before)
        _selected.reset();
    std::erase_if(_scrolls, [&](ScrollArea const& area) { return !reg.is_entity_valid(area.entity) || !find<Scroll>(reg, area.entity); });
    if (_back && !reg.is_entity_valid(_back->second))
        _back.reset();
}

void Interface::read_mouse(ecs::registry& reg)
{
    bool moved = false;
    if (auto events = reg.event<input::CursorMovedEvent>(); events.is_valid())
        for (auto const& event : events->read()) {
            _cursor = { event.x, event.y };
            moved = true;
        }
    // Locked, the cursor is nowhere.
    auto const window = reg.resource<renderer::WindowInfo>();
    bool const free = !window.is_valid() || window->effective_cursor_mode() == renderer::WindowInfo::CursorMode::Visible;
    if (!free)
        _cursor = { -1.0f, -1.0f };
    std::optional<std::size_t> over;
    for (std::size_t i = 0; free && i < _targets.size(); ++i)
        if (Target const& target = _targets[i]; target.shown.holds(_cursor) && (!over || target.layer >= _targets[*over].layer))
            over = i;
    _over = over;
    // Of an arrow, its row.
    auto const row_of = [&](std::size_t index) {
        std::optional<std::size_t> row;
        for (std::size_t i = 0; i < _targets.size(); ++i)
            if (_targets[i].keyboard && _targets[i].shown.holds(_cursor) && (!row || _targets[i].layer >= _targets[*row].layer))
                row = i;
        return _targets[index].keyboard ? std::optional(index) : row;
    };
    // Only when the mouse moves: the keyboard keeps its selection under a
    // still cursor.
    if (over && moved && !_pressed)
        if (auto const row = row_of(*over))
            _selected = row;
    auto const slide_to_cursor = [&](Target const& target) {
        Rect const along = target.track.value_or(Rect{ target.position, target.position + target.size });
        slide(reg, target, (_cursor.x - along.low.x) / std::max(along.high.x - along.low.x, 1.0f));
    };
    auto const pull = [&](ScrollArea const& area) {
        Scroll *scroll = find<Scroll>(reg, area.entity);
        if (!area.bar)
            return;
        float const tall = area.bar->high.y - area.bar->low.y;
        float const way = area.view.high.y - area.view.low.y - tall;
        float const share = (_cursor.y - _pulled_from - area.view.low.y) / std::max(way, 1.0f);
        scroll->offset = scroll->shown = std::clamp(share, 0.0f, 1.0f) * std::max(scroll->content - scroll->seen, 0.0f);
        scroll->held = true;
    };
    if (auto events = reg.event<input::MouseButtonEvent>(); events.is_valid())
        for (auto const& event : events->read()) {
            if (event.button != input::MouseButton::Left)
                continue;
            if (!event.pressed) {
                _pressed.reset();
                _pulled.reset();
                continue;
            }
            for (ScrollArea const& area : _scrolls)
                if (free && area.bar && area.bar->holds(_cursor)) {
                    _pulled = area.entity;
                    _pulled_from = _cursor.y - area.bar->low.y;
                }
            if (!over || _pulled)
                continue;
            if (auto const row = row_of(*over))
                _selected = row;
            _pressed = _targets[*over].entity;
            if (find<Slider>(reg, _targets[*over].entity))
                slide_to_cursor(_targets[*over]);
            if (!_targets[*over].is_field)
                choose(reg, *over);
        }
    if (moved && _pressed)
        for (Target const& target : _targets)
            if (target.entity == *_pressed && find<Slider>(reg, target.entity)) {
                slide_to_cursor(target);
                send(reg, find<Button>(reg, target.entity)->action, target.entity);
            }
    if (moved && _pulled)
        for (ScrollArea const& area : _scrolls)
            if (area.entity == *_pulled)
                pull(area);
    if (auto events = reg.event<input::MouseWheelEvent>(); events.is_valid() && free)
        for (auto const& event : events->read())
            for (ScrollArea const& area : _scrolls)
                if (area.view.holds(_cursor))
                    scroll(reg, area.entity, -event.y * find<Scroll>(reg, area.entity)->step);
}

// And the gamepads, whose buttons stand for keys.
void Interface::read_keys(ecs::registry& reg, float dt)
{
    using input::KeyCode;
    auto const field = typing();
    std::string text;
    if (field)
        text = reg.resource<Values>()->text(find<Field>(reg, *field)->value);
    std::string old = text;
    if (auto events = reg.event<input::TextEvent>(); events.is_valid() && field)
        for (auto const& event : events->read())
            if (event.codepoint >= 32 && event.codepoint != 127 && length(text) < find<Field>(reg, *field)->max_length)
                append(text, event.codepoint);

    auto const down = [&](KeyCode key) {
        if (key == KeyCode::Backspace) {
            erase_last(text);
            return;
        }
        // With what was typed in the same frame.
        if (field && text != old) {
            reg.resource<Values>()->set(find<Field>(reg, *field)->value, text);
            old = text;
        }
        press(reg, key);
    };
    auto const hold = [&](KeyCode key, bool pressed) {
        bool const repeats = key == KeyCode::Up || key == KeyCode::Down || key == KeyCode::Left || key == KeyCode::Right || key == KeyCode::Backspace;
        if (pressed && repeats) {
            _held = key;
            _held_for = 0.0f;
        } else if (_held == key) {
            _held.reset();
        }
    };
    if (auto const keys = reg.event<input::KeyEvent>(); keys.is_valid())
        for (auto const& event : keys->read()) {
            if (event.key == KeyCode::LeftShift || event.key == KeyCode::RightShift)
                _shift = event.pressed;
            hold(event.key, event.pressed);
            if (event.pressed)
                down(event.key);
        }
    if (auto const buttons = reg.event<input::GamepadButtonEvent>(); buttons.is_valid())
        for (auto const& event : buttons->read()) {
            using input::GamepadButton;
            std::optional<KeyCode> key;
            switch (event.button) {
                case GamepadButton::Up: key = KeyCode::Up; break;
                case GamepadButton::Down: key = KeyCode::Down; break;
                case GamepadButton::Left: key = KeyCode::Left; break;
                case GamepadButton::Right: key = KeyCode::Right; break;
                case GamepadButton::South: key = KeyCode::Enter; break;
                case GamepadButton::East: key = KeyCode::Escape; break;
                case GamepadButton::LeftShoulder: key = KeyCode::PageUp; break;
                case GamepadButton::RightShoulder: key = KeyCode::PageDown; break;
                default: break;
            }
            if (!key)
                continue;
            hold(*key, event.pressed);
            if (event.pressed)
                down(*key);
        }
    if (_held && dt > 0.0f) {
        _held_for += dt;
        for (int times = 0; _held_for > kFirstRepeat && times < 4; ++times) {
            _held_for -= kRepeat;
            down(*_held);
        }
    }
    if (field && text != old)
        reg.resource<Values>()->set(find<Field>(reg, *field)->value, text);
}

}

#include "ui/Interface.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "ecs/Event.hpp"
#include "graphics/TextMetrics.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/InputEvents.hpp"
#include "scene/Scene.hpp"
#include "ui/Components.hpp"
#include "ui/Values.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <tuple>
#include <unordered_map>

namespace ui {

namespace {

template<typename T>
T *find(ecs::registry& reg, ecs::entity entity)
{
    auto& all = reg.get_components<T>();
    return all.contains(entity) ? &*all[entity] : nullptr;
}

std::uint32_t scene_of(ecs::registry& reg, ecs::entity entity)
{
    auto const *object = find<ecs::SceneObject>(reg, entity);
    return object ? object->scene : 0;
}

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

// Every box of the window, as a tree, for one frame.
class Layout {
public:
    struct Node {
        ecs::entity entity;
        Box *box;
        Stack const *stack;
        components2d::Text const *text;
        float ratio = 1.0f; // of its width: a Bar's
        glm::vec2 text_size{ 0.0f, 0.0f };
        std::vector<std::size_t> children;
        glm::vec2 wanted{ 0.0f, 0.0f }; // without what its parent decides
        glm::vec2 position{ 0.0f, 0.0f };
        glm::vec2 size{ 0.0f, 0.0f };
        int layer = 0;
        int root_layer = 0;
        bool visible = false;
        glm::vec2 point{ 0.0f, 0.0f }; // the entity's own position
    };

    Layout(ecs::registry& reg, glm::vec2 window) : _reg(reg)
    {
        complete();
        collect();
        for (std::size_t const root : _roots) {
            measure(root);
            place(root, { 0.0f, 0.0f }, window, true, 0, _nodes[root].box->layer);
        }
        // What is in a loop of parents belongs to no window: hidden.
        for (Node& node : _nodes)
            write(node);
        for (Node const& node : _nodes)
            move(node);
    }

    std::vector<Node> const& nodes() const { return _nodes; }

private:
    // What a box needs to be drawn somewhere.
    void complete()
    {
        for (std::size_t const id : std::vector(_reg.get_components<Box>().used_indices())) {
            ecs::entity const entity(id);
            if (!find<ecs::Transform>(_reg, entity))
                _reg.emplace_component<ecs::Transform>(entity);
            if (!find<ecs::GlobalTransform>(_reg, entity))
                _reg.emplace_component<ecs::GlobalTransform>(entity).matrix = glm::mat4(1.0f);
            if (!find<components2d::Visibility>(_reg, entity))
                _reg.emplace_component<components2d::Visibility>(entity);
            if (!find<components2d::Layer>(_reg, entity))
                _reg.emplace_component<components2d::Layer>(entity);
        }
    }

    void collect()
    {
        auto const values = _reg.resource<Values>();
        auto const metrics = _reg.resource<renderer::TextMetrics>();
        for (std::size_t const id : _reg.get_components<Box>().used_indices()) {
            ecs::entity const entity(id);
            Node node{ entity, find<Box>(_reg, entity), find<Stack>(_reg, entity), find<components2d::Text>(_reg, entity) };
            if (auto const *bar = find<Bar>(_reg, entity); bar && values->has(bar->value))
                node.ratio = static_cast<float>(std::clamp(values->number(bar->value), 0.0, 1.0));
            if (node.text && !node.text->content.empty())
                node.text_size = metrics.is_valid() ? metrics->measure(*node.text) : renderer::estimate_text(*node.text);
            _found.emplace(id, _nodes.size());
            _nodes.push_back(std::move(node));
        }
        for (std::size_t i = 0; i < _nodes.size(); ++i) {
            auto const parent = find<ecs::GlobalTransform>(_reg, _nodes[i].entity)->_parent;
            auto const at = parent ? _found.find(static_cast<std::size_t>(*parent)) : _found.end();
            (at == _found.end() ? _roots : _nodes[at->second].children).push_back(i);
        }
        // Entities' numbers say nothing of the order: the scene's do.
        auto const rank = [&](std::size_t i) {
            auto const *object = find<ecs::SceneObject>(_reg, _nodes[i].entity);
            return std::tuple(_nodes[i].box->order, object ? object->id : 0, static_cast<std::size_t>(_nodes[i].entity));
        };
        for (Node& node : _nodes)
            std::ranges::sort(node.children, {}, rank);
    }

    static int main_axis(Stack const& stack) { return stack.direction == Stack::Direction::Row ? 0 : 1; }

    // From the inside out. What is in % waits for its parent: nothing here.
    void measure(std::size_t index)
    {
        Node& node = _nodes[index];
        glm::vec2 content = node.text_size;
        int shown = 0;
        for (std::size_t const child_index : node.children) {
            measure(child_index);
            Node const& child = _nodes[child_index];
            if (!child.box->visible)
                continue;
            if (!node.stack) {
                content = glm::max(content, child.wanted + glm::abs(child.box->offset));
                continue;
            }
            int const along = main_axis(*node.stack);
            content[along] += child.wanted[along] + (shown++ > 0 ? node.stack->spacing : 0.0f);
            content[1 - along] = std::max(content[1 - along], child.wanted[1 - along]);
        }
        for (int axis = 0; axis < 2; ++axis)
            switch (axis == 0 ? node.box->width : node.box->height) {
                case Box::Size::Content: node.wanted[axis] = content[axis] + 2.0f * node.box->padding[axis]; break;
                case Box::Size::Pixels: node.wanted[axis] = node.box->size[axis]; break;
                case Box::Size::Percent: node.wanted[axis] = 0.0f; break;
            }
    }

    static glm::vec2 size_in(Node const& node, glm::vec2 parent)
    {
        glm::vec2 size = node.wanted;
        if (node.box->width == Box::Size::Percent)
            size.x = parent.x * node.box->size.x * 0.01f;
        if (node.box->height == Box::Size::Percent)
            size.y = parent.y * node.box->size.y * 0.01f;
        return size;
    }

    void place(std::size_t index, glm::vec2 corner, glm::vec2 room, bool visible, int layer, int root_layer)
    {
        Node& node = _nodes[index];
        node.size = size_in(node, room);
        node.position = corner + room * node.box->anchor + node.box->offset - node.size * node.box->pivot;
        settle(node, visible, layer, root_layer);
    }

    // Its size and position known: the rest, and its children.
    void settle(Node& node, bool visible, int layer, int root_layer)
    {
        node.size.x *= node.ratio;
        node.visible = visible && node.box->visible && node.ratio > 0.0f;
        node.layer = layer + node.box->layer;
        node.root_layer = root_layer;
        glm::vec2 const corner = node.position + node.box->padding;
        glm::vec2 const room = glm::max(node.size - 2.0f * node.box->padding, glm::vec2(0.0f));
        if (!node.stack) {
            for (std::size_t const child : node.children)
                place(child, corner, room, node.visible, node.layer + 1, root_layer);
            return;
        }

        int const along = main_axis(*node.stack);
        float const share = node.stack->align == Stack::Align::Start ? 0.0f
            : node.stack->align == Stack::Align::Center ? 0.5f : 1.0f;
        float at = 0.0f;
        for (std::size_t const child_index : node.children) {
            Node& child = _nodes[child_index];
            child.size = size_in(child, room);
            glm::vec2 from{ 0.0f };
            from[along] = at;
            from[1 - along] = (room[1 - along] - child.size[1 - along]) * share;
            child.position = corner + from + child.box->offset;
            if (child.box->visible)
                at += child.size[along] + node.stack->spacing;
            settle(child, node.visible, node.layer + 1, root_layer);
        }
    }

    // To whole pixels: a text between two is blurred.
    void write(Node& node)
    {
        glm::vec2 const low = glm::round(node.position);
        glm::vec2 const size = glm::round(node.position + node.size) - low;
        node.box->rect_position = low;
        node.box->rect_size = size;
        find<components2d::Visibility>(_reg, node.entity)->visible = node.visible;
        find<components2d::Layer>(_reg, node.entity)->order = node.layer;

        glm::vec2 at = low;
        if (node.text) {
            glm::vec2 const inside = size - 2.0f * node.box->padding;
            float const share = node.text->align == components2d::Text::Align::Left ? 0.0f
                : node.text->align == components2d::Text::Align::Center ? 0.5f : 1.0f;
            at = glm::round(low + node.box->padding + glm::vec2(inside.x * share, (inside.y - node.text_size.y) * 0.5f));
        }
        if (auto *circle = find<components2d::Circle>(_reg, node.entity)) {
            circle->radius = std::min(size.x, size.y) * 0.5f;
            at = low + size * 0.5f;
        }
        if (auto *rect = find<components2d::Rect>(_reg, node.entity)) {
            rect->size = size;
            at = low + size * 0.5f;
        }
        node.point = at;
    }

    // At once, and the same as what TransformSystem will make of it: a frame
    // may have no tick before it's drawn.
    void move(Node const& node)
    {
        auto& global = *find<ecs::GlobalTransform>(_reg, node.entity);
        auto& transform = *find<ecs::Transform>(_reg, node.entity);
        glm::vec3 local(node.point, 0.0f);
        if (global._parent && _reg.is_entity_valid(*global._parent)) {
            if (auto const parent = _found.find(static_cast<std::size_t>(*global._parent)); parent != _found.end())
                local -= glm::vec3(_nodes[parent->second].point, 0.0f);
            else if (auto const *other = find<ecs::GlobalTransform>(_reg, *global._parent))
                local -= other->get_position();
        }
        if (transform.get_local_position() != local)
            transform.set_local_position(local);
        global.matrix = glm::mat4(1.0f);
        global.matrix[3] = glm::vec4(node.point, 0.0f, 1.0f);
    }

    ecs::registry& _reg;
    std::vector<Node> _nodes;
    std::unordered_map<std::size_t, std::size_t> _found; // an entity's node
    std::vector<std::size_t> _roots;
};

}

void Interface::layout(ecs::registry& reg, glm::vec2 window)
{
    auto const values = reg.resource<Values>();
    auto& texts = reg.get_components<components2d::Text>();
    for (std::size_t const id : reg.get_components<Label>().used_indices())
        if (texts.contains(id))
            texts[id]->content = values->fill(reg.get_components<Label>()[id]->text);
    auto const typed = typing();
    for (std::size_t const id : reg.get_components<Field>().used_indices())
        if (texts.contains(id)) {
            Field const& field = *reg.get_components<Field>()[id];
            texts[id]->content = field.prefix + values->text(field.value) + (typed == ecs::entity(id) ? "_" : "");
        }

    Layout const layout(reg, window);

    // What can be chosen: on the screen in front only.
    std::optional<Target> const before = _selected ? std::optional(_targets[*_selected]) : std::nullopt;
    _targets.clear();
    _selected.reset();
    int front = 0;
    for (auto const& node : layout.nodes()) {
        auto const *button = find<Button>(reg, node.entity);
        bool const is_field = find<Field>(reg, node.entity) != nullptr;
        if (!node.visible || !(is_field || (button && button->enabled)))
            continue;
        if (_targets.empty() || node.root_layer > front) {
            _targets.clear();
            front = node.root_layer;
        }
        if (node.root_layer == front)
            _targets.push_back({ node.entity, scene_of(reg, node.entity), is_field, node.box->rect_position,
                node.box->rect_size, node.layer });
    }
    std::ranges::stable_sort(_targets, {}, [](Target const& target) { return std::tuple(target.position.y, target.position.x); });
    for (std::size_t i = 0; before && i < _targets.size(); ++i)
        if (_targets[i].entity == before->entity && _targets[i].scene == before->scene)
            _selected = i;
    if (!_selected && !_targets.empty())
        _selected = 0;

    auto const current = selected();
    for (std::size_t const id : reg.get_components<Button>().used_indices()) {
        Button const& button = *reg.get_components<Button>()[id];
        renderer::Color const color = current == ecs::entity(id) ? button.selected_color : button.color;
        if (auto *rect = find<components2d::Rect>(reg, ecs::entity(id)))
            rect->color = color;
        else if (texts.contains(id))
            texts[id]->color = color;
    }
    for (std::size_t const id : reg.get_components<Bar>().used_indices()) {
        Bar const& bar = *reg.get_components<Bar>()[id];
        float const ratio = values->has(bar.value) ? static_cast<float>(std::clamp(values->number(bar.value), 0.0, 1.0)) : 1.0f;
        glm::vec4 const color = glm::mix(bar.empty_color.value(), bar.full_color.value(), ratio);
        if (auto *rect = find<components2d::Rect>(reg, ecs::entity(id)))
            rect->color = renderer::Color(color.r, color.g, color.b, color.a);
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

void Interface::choose(ecs::registry& reg, Target const& target) const
{
    std::string const action = target.is_field ? find<Field>(reg, target.entity)->action : find<Button>(reg, target.entity)->action;
    if (!action.empty())
        reg.resource<Clicks>()->add({ action, target.entity });
}

void Interface::input(ecs::registry& reg)
{
    // Scenes may have come and gone since layout().
    std::size_t const before = _targets.size();
    std::erase_if(_targets, [&](Target const& target) {
        return !reg.is_entity_valid(target.entity) || scene_of(reg, target.entity) != target.scene
            || !(target.is_field ? find<Field>(reg, target.entity) != nullptr : find<Button>(reg, target.entity) != nullptr);
    });
    if (_targets.size() != before)
        _selected.reset();

    bool moved = false;
    if (auto events = reg.event<input::CursorMovedEvent>(); events.is_valid())
        for (auto const& event : events->read()) {
            _cursor = { event.x, event.y };
            moved = true;
        }
    // Locked, the cursor is nowhere.
    auto const window = reg.resource<renderer::WindowInfo>();
    bool const free = !window.is_valid() || window->effective_cursor_mode() == renderer::WindowInfo::CursorMode::Visible;
    std::optional<std::size_t> over;
    for (std::size_t i = 0; free && i < _targets.size(); ++i) {
        Target const& target = _targets[i];
        glm::vec2 const inside = _cursor - target.position;
        if (inside.x >= 0.0f && inside.y >= 0.0f && inside.x < target.size.x && inside.y < target.size.y
            && (!over || target.layer >= _targets[*over].layer))
            over = i;
    }
    // Only when the mouse moves: the keyboard keeps its selection under a
    // still cursor.
    if (over && moved)
        _selected = over;
    if (auto events = reg.event<input::MouseButtonEvent>(); events.is_valid() && over)
        for (auto const& event : events->read())
            if (event.pressed && event.button == input::MouseButton::Left) {
                _selected = over;
                if (!_targets[*over].is_field)
                    choose(reg, _targets[*over]);
            }
    if (_targets.empty())
        return;

    auto const field = typing();
    std::string text;
    if (field)
        text = reg.resource<Values>()->text(find<Field>(reg, *field)->value);
    std::string const old = text;
    if (auto events = reg.event<input::TextEvent>(); events.is_valid() && field)
        for (auto const& event : events->read())
            if (event.codepoint >= 32 && event.codepoint != 127 && length(text) < find<Field>(reg, *field)->max_length)
                append(text, event.codepoint);

    auto const keys = reg.event<input::KeyEvent>();
    if (!keys.is_valid())
        return;
    for (auto const& event : keys->read()) {
        if (!event.pressed)
            continue;
        using input::KeyCode;
        std::size_t const count = _targets.size();
        std::size_t const at = _selected.value_or(0);
        switch (event.key) {
            case KeyCode::Backspace:
                erase_last(text);
                break;
            // Letters (by position: Z and S on AZERTY) go to the field.
            case KeyCode::W:
            case KeyCode::S:
                if (!field)
                    _selected = (at + (event.key == KeyCode::S ? 1 : count - 1)) % count;
                break;
            case KeyCode::Up:
            case KeyCode::Left:
                _selected = (at + count - 1) % count;
                break;
            case KeyCode::Down:
            case KeyCode::Right:
            case KeyCode::Tab:
                _selected = (at + 1) % count;
                break;
            case KeyCode::Enter:
            case KeyCode::KpEnter:
                // With what was typed in the same frame.
                if (field && text != old)
                    reg.resource<Values>()->set(find<Field>(reg, *field)->value, text);
                choose(reg, _targets[at]);
                break;
            default:
                break;
        }
    }
    if (field && text != old)
        reg.resource<Values>()->set(find<Field>(reg, *field)->value, text);
}

}

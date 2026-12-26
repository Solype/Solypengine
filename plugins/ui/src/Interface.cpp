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
#include "ui/Scale.hpp"
#include "ui/Values.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <tuple>

namespace ui {

namespace {

// Seconds a key is held before it counts again, then between two times.
constexpr float kFirstRepeat = 0.4f;
constexpr float kRepeat = 0.07f;
// How fast a Scroll goes to where it was sent, times a second.
constexpr float kScrollSpeed = 16.0f;

template<typename T>
T *find(sparse_array<T>& all, std::size_t entity)
{
    return all.contains(entity) ? &*all[entity] : nullptr;
}
template<typename T>
T *find(ecs::registry& reg, ecs::entity entity)
{
    return find(reg.get_components<T>(), entity);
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

// `text` with a new line instead of a space wherever a line would be wider than
// `width`. A word wider than that alone has a line of its own.
template<typename Measure>
std::string wrapped(std::string const& text, float width, Measure const& width_of)
{
    std::string all;
    std::string line;
    for (std::size_t at = 0; at <= text.size();) {
        std::size_t const end = std::min(text.find_first_of(" \n", at), text.size());
        std::string const word = text.substr(at, end - at);
        if (line.empty()) {
            line = word;
        } else if (width_of(line + " " + word) <= width) {
            line += " " + word;
        } else {
            all += line + "\n";
            line = word;
        }
        if (end == text.size())
            break;
        if (text[end] == '\n') {
            all += line + "\n";
            line.clear();
        }
        at = end + 1;
    }
    return all + line;
}

glm::vec4 value_of(renderer::Color const& color) { return color.value(); }
renderer::Color color_of(glm::vec4 value) { return { value.r, value.g, value.b, value.a }; }

float ratio_of(Bar const& bar, Values const& values)
{
    if (!values.has(bar.value))
        return 1.0f;
    double const wide = static_cast<double>(bar.max) - static_cast<double>(bar.min);
    return wide == 0.0 ? 0.0f : static_cast<float>(std::clamp((values.number(bar.value) - static_cast<double>(bar.min)) / wide, 0.0, 1.0));
}

}

// Every box of the window, as a tree: found once, then gone over from the
// outside in and back, only where it is visible.
struct Interface::Tree {
    Interface& ui;
    ecs::registry& reg;
    glm::vec2 window; // in the boxes' pixels
    float scale;
    float dt;
    bool editing;

    sparse_array<Box>& boxes = reg.get_components<Box>();
    sparse_array<Stack>& stacks = reg.get_components<Stack>();
    sparse_array<Bar>& bars = reg.get_components<Bar>();
    sparse_array<Label>& labels = reg.get_components<Label>();
    sparse_array<Field>& fields = reg.get_components<Field>();
    sparse_array<Button>& buttons = reg.get_components<Button>();
    sparse_array<When>& whens = reg.get_components<When>();
    sparse_array<Appear>& appears = reg.get_components<Appear>();
    sparse_array<Scroll>& scrolls = reg.get_components<Scroll>();
    sparse_array<ScrollBar>& scroll_bars = reg.get_components<ScrollBar>();
    sparse_array<ecs::SceneObject>& objects = reg.get_components<ecs::SceneObject>();
    sparse_array<ecs::Transform>& transforms = reg.get_components<ecs::Transform>();
    sparse_array<ecs::GlobalTransform>& globals = reg.get_components<ecs::GlobalTransform>();
    sparse_array<components2d::Text>& texts = reg.get_components<components2d::Text>();
    sparse_array<components2d::Rect>& rects = reg.get_components<components2d::Rect>();
    sparse_array<components2d::Circle>& circles = reg.get_components<components2d::Circle>();
    sparse_array<components2d::Sprite>& sprites = reg.get_components<components2d::Sprite>();
    sparse_array<components2d::Visibility>& visibilities = reg.get_components<components2d::Visibility>();
    sparse_array<components2d::Layer>& layers = reg.get_components<components2d::Layer>();
    sparse_array<components2d::Opacity>& opacities = reg.get_components<components2d::Opacity>();
    sparse_array<components2d::Clip>& clips = reg.get_components<components2d::Clip>();
    ecs::Resource<Values> values = reg.resource<Values>();
    ecs::Resource<renderer::TextMetrics> metrics = reg.resource<renderer::TextMetrics>();
    std::uint64_t version = metrics.is_valid() ? metrics->version : 0;
    std::optional<ecs::entity> typed = ui.typing();

    std::vector<Node>& nodes = ui._nodes;

    Box& box(std::size_t node) { return *boxes[nodes[node].entity]; }

    // What a box needs to be drawn somewhere.
    void complete()
    {
        std::size_t const count = boxes.used_indices().size();
        nodes.assign(count, Node{});
        ui._node_of.assign(reg.entity_id_limit(), kNone);
        for (std::size_t i = 0; i < count; ++i) {
            std::size_t const id = boxes.used_indices()[i];
            ecs::entity const entity = reg.entity_from_index(id);
            nodes[i].entity = entity;
            ui._node_of[id] = i;
            if (!transforms.contains(id))
                reg.emplace_component<ecs::Transform>(entity);
            if (!globals.contains(id))
                reg.emplace_component<ecs::GlobalTransform>(entity).matrix = glm::mat4(1.0f);
            if (!visibilities.contains(id))
                reg.emplace_component<components2d::Visibility>(entity);
            if (!layers.contains(id))
                reg.emplace_component<components2d::Layer>(entity);
        }
    }

    // Who is in whom.
    void link()
    {
        ui._first.assign(nodes.size() + 1, kNone); // the last: the window's
        ui._next.assign(nodes.size(), kNone);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            auto const& parent = globals[nodes[i].entity]->_parent;
            std::size_t const of = parent ? static_cast<std::size_t>(*parent) : ui._node_of.size();
            nodes[i].parent = of < ui._node_of.size() ? ui._node_of[of] : kNone;
            std::size_t& first = ui._first[nodes[i].parent == kNone ? nodes.size() : nodes[i].parent];
            ui._next[i] = first;
            first = i;
        }
    }

    bool wanted(std::size_t node)
    {
        Box& box = this->box(node);
        if (When const *when = editing ? nullptr : find(whens, nodes[node].entity)) {
            std::string const text = values->text(when->value);
            box.visible = when->equals.empty() ? !text.empty() : text == when->equals;
        }
        return box.visible;
    }

    void hide(std::size_t node)
    {
        ecs::entity const entity = nodes[node].entity;
        nodes[node].seen = true;
        visibilities[entity]->visible = false;
        if (Appear *appear = find(appears, entity))
            appear->since = 0.0f;
        if (Scroll *scroll = find(scrolls, entity); scroll && scroll->speed > 0.0f) {
            scroll->offset = scroll->shown = 0.0f;
            scroll->held = false;
        }
        for (std::size_t kid = ui._first[node]; kid != kNone; kid = ui._next[kid])
            hide(kid);
    }

    // The visible ones, parents first, their children in order.
    void gather(std::size_t node)
    {
        std::size_t const from = ui._kids.size();
        for (std::size_t kid = ui._first[node == kNone ? nodes.size() : node]; kid != kNone; kid = ui._next[kid])
            if (wanted(kid))
                ui._kids.push_back(kid);
            else
                hide(kid);
        std::size_t const count = ui._kids.size() - from;
        // Entities' numbers say nothing of the order: the scene's do.
        std::sort(ui._kids.begin() + static_cast<std::ptrdiff_t>(from), ui._kids.end(), [this](std::size_t a, std::size_t b) {
            auto const rank = [this](std::size_t i) {
                auto const *object = find(objects, nodes[i].entity);
                return std::tuple(box(i).order, object ? object->id : 0, static_cast<std::size_t>(nodes[i].entity));
            };
            return rank(a) < rank(b);
        });
        if (node != kNone) {
            nodes[node].first_kid = from;
            nodes[node].kids = count;
        }
        for (std::size_t i = from; i < from + count; ++i) {
            std::size_t const kid = ui._kids[i];
            nodes[kid].seen = nodes[kid].visible = true;
            ui._order.push_back(kid);
            gather(kid);
        }
    }

    // --- Along x, then along y once the texts know their width ---

    static int main_axis(Stack const& stack) { return stack.direction == Stack::Direction::Row ? 0 : 1; }
    static Box::Size size_kind(Box const& box, int axis) { return axis == 0 ? box.width : box.height; }

    void fill_text(Node& node)
    {
        auto *text = find(texts, node.entity);
        if (!text)
            return;
        std::string content;
        if (Label const *label = find(labels, node.entity)) {
            content = values->fill(label->text);
            // Its lines are made once its width is known.
            if (label->wrap) {
                ui._measured[node.entity].whole = std::move(content);
                return;
            }
        } else if (Field const *field = find(fields, node.entity)) {
            content = field->prefix + values->text(field->value) + (typed == node.entity ? "_" : "");
        } else {
            return;
        }
        if (text->content != content)
            text->content = std::move(content);
    }

    glm::vec2 measured(components2d::Text const& text)
    {
        return metrics.is_valid() ? metrics->measure(text) : renderer::estimate_text(text);
    }
    void measure_text(Node& node, float width)
    {
        auto *text = find(texts, node.entity);
        if (!text)
            return;
        Label const *label = find(labels, node.entity);
        bool const wraps = label && label->wrap;
        if (!wraps && text->content.empty())
            return;
        Measured& known = ui._measured[node.entity];
        std::string const& content = wraps ? known.whole : text->content;
        if (known.version != version || known.size != text->size || known.font.value() != text->font.value() || known.width != width || known.text != content) {
            known.version = version;
            known.size = text->size;
            known.font = text->font;
            known.width = width;
            known.text = content;
            if (wraps) {
                components2d::Text one = *text;
                known.laid = wrapped(content, width, [&](std::string const& line) {
                    one.content = line;
                    return measured(one).x;
                });
                one.content = known.laid;
                known.room = known.laid.empty() ? glm::vec2(0.0f) : measured(one);
            } else {
                known.room = measured(*text);
            }
        }
        if (wraps && text->content != known.laid)
            text->content = known.laid;
        node.text = known.room;
    }

    // From the inside out. What is in % waits for its parent: nothing here.
    void measure(int axis)
    {
        for (std::size_t i = ui._order.size(); i-- > 0;) {
            Node& node = nodes[ui._order[i]];
            Box const& box = *boxes[node.entity];
            Stack const *stack = find(stacks, node.entity);
            float content = node.text[axis];
            int shown = 0;
            for (std::size_t k = node.first_kid; k < node.first_kid + node.kids; ++k) {
                Node const& kid = nodes[ui._kids[k]];
                if (scroll_bars.contains(kid.entity))
                    continue;
                if (!stack)
                    content = std::max(content, kid.wanted[axis] + std::abs(boxes[kid.entity]->offset[axis]));
                else if (main_axis(*stack) == axis)
                    content += kid.wanted[axis] + (shown++ > 0 ? stack->spacing : 0.0f);
                else
                    content = std::max(content, kid.wanted[axis]);
            }
            if (Scroll *scroll = axis == 1 ? find(scrolls, node.entity) : nullptr)
                scroll->content = content;
            switch (size_kind(box, axis)) {
                case Box::Size::Content: node.wanted[axis] = content + 2.0f * box.padding[axis]; break;
                case Box::Size::Pixels: node.wanted[axis] = box.size[axis]; break;
                case Box::Size::Percent: node.wanted[axis] = 0.0f; break;
            }
        }
    }

    // From the outside in.
    void settle_size(int axis)
    {
        for (std::size_t const index : ui._order) {
            Node& node = nodes[index];
            Box const& box = *boxes[node.entity];
            float const room = node.parent == kNone ? window[axis]
                : std::max(nodes[node.parent].size[axis] * (axis == 0 ? nodes[node.parent].ratio : 1.0f) - 2.0f * boxes[nodes[node.parent].entity]->padding[axis], 0.0f);
            node.size[axis] = size_kind(box, axis) == Box::Size::Percent ? room * box.size[axis] * 0.01f : node.wanted[axis];
            if (axis == 0) {
                if (Bar const *bar = find(bars, node.entity))
                    node.ratio = ratio_of(*bar, *values.operator->().operator->());
                if (Label const *label = find(labels, node.entity); label && label->wrap)
                    measure_text(node, std::max(node.size.x - 2.0f * box.padding.x, 1.0f));
            }
        }
    }

    // --- Places ---

    Rect in_window(glm::vec2 position, glm::vec2 size) const
    {
        glm::vec2 const low = glm::round(position * scale);
        return { low, glm::round((position + size) * scale) };
    }

    // Its size and position known: the rest, and where its children are.
    void settle(std::size_t index)
    {
        Node& node = nodes[index];
        ecs::entity const entity = node.entity;
        Box& box = *boxes[entity];
        Node const *parent = node.parent == kNone ? nullptr : &nodes[node.parent];
        node.root = parent ? parent->root : index;
        node.layer = (parent ? parent->layer + 1 : 0) + box.layer;
        node.opacity = (parent ? parent->opacity : 1.0f) * std::clamp(box.opacity, 0.0f, 1.0f);
        node.button = buttons.contains(entity) ? index : parent ? parent->button : kNone;
        node.scroll = parent && scrolls.contains(parent->entity) ? node.parent : parent ? parent->scroll : kNone;

        if (Appear *appear = find(appears, entity)) {
            appear->since += std::max(dt, 0.0f);
            float const past = appear->since - appear->delay;
            float const t = dt < 0.0f || past >= appear->time ? 1.0f : std::clamp(past / std::max(appear->time, 1e-3f), 0.0f, 1.0f);
            float const left = (1.0f - t) * (1.0f - t) * (1.0f - t);
            node.position += appear->from * left;
            node.opacity *= 1.0f - left;
        }

        glm::vec2 corner = node.position + box.padding;
        glm::vec2 const room = glm::max(node.size * glm::vec2(node.ratio, 1.0f) - 2.0f * box.padding, glm::vec2(0.0f));
        std::optional<Rect> inside = node.clip;
        Scroll *const scroll = find(scrolls, entity);
        if (scroll) {
            scroll->seen = room.y;
            float const most = std::max(scroll->content - room.y, 0.0f);
            if (scroll->speed > 0.0f && !scroll->held && !editing)
                scroll->offset += scroll->speed * std::max(dt, 0.0f);
            scroll->offset = std::clamp(scroll->offset, 0.0f, most);
            bool const alone = scroll->speed > 0.0f && !scroll->held;
            scroll->shown = dt < 0.0f || alone || std::abs(scroll->offset - scroll->shown) < 0.3f ? scroll->offset
                : scroll->shown + (scroll->offset - scroll->shown) * (1.0f - std::exp(-kScrollSpeed * dt));
            corner.y -= scroll->shown;
            Rect view = in_window(node.position, node.size);
            if (inside) {
                view.low = glm::max(view.low, inside->low);
                view.high = glm::max(glm::min(view.high, inside->high), view.low);
            }
            inside = view;
        }

        Stack const *stack = find(stacks, entity);
        int const along = stack ? main_axis(*stack) : 0;
        float const share = !stack || stack->align == Stack::Align::Start ? 0.0f : stack->align == Stack::Align::Center ? 0.5f : 1.0f;
        float at = 0.0f;
        for (std::size_t k = node.first_kid; k < node.first_kid + node.kids; ++k) {
            Node& kid = nodes[ui._kids[k]];
            Box const& its = *boxes[kid.entity];
            kid.clip = inside;
            if (ScrollBar const *bar = scroll ? find(scroll_bars, kid.entity) : nullptr) {
                // Beside the padding: nothing else goes there.
                float const whole = std::max(scroll->content, 1.0f);
                kid.size.y = std::min(std::max(room.y * scroll->seen / whole, bar->min_height), room.y);
                float const most = std::max(scroll->content - scroll->seen, 0.0f);
                kid.position = { node.position.x + node.size.x * its.anchor.x + its.offset.x - kid.size.x * its.pivot.x,
                    node.position.y + box.padding.y + (most > 0.0f ? scroll->shown / most : 0.0f) * (room.y - kid.size.y) };
                kid.visible = most > 0.5f;
            } else if (stack) {
                glm::vec2 from{ 0.0f };
                from[along] = at;
                from[1 - along] = (room[1 - along] - kid.size[1 - along]) * share;
                kid.position = corner + from + its.offset;
                at += kid.size[along] + stack->spacing;
            } else {
                kid.position = corner + room * its.anchor + its.offset - kid.size * its.pivot;
            }
        }
        node.size.x *= node.ratio;
        write(node, box);
    }

    // To whole pixels: a text between two is blurred.
    void write(Node& node, Box& box)
    {
        ecs::entity const entity = node.entity;
        Rect const rect = in_window(node.position, node.size);
        glm::vec2 const low = rect.low;
        glm::vec2 const size = rect.high - rect.low;
        box.rect_position = low;
        box.rect_size = size;
        // Its children may still show, a Bar's empty or not.
        bool visible = node.visible && node.ratio > 0.0f && node.opacity > 0.0f;
        bool cut = false;
        if (node.clip) {
            Rect const& clip = *node.clip;
            // Nothing left of it: a box without a size may hold a text.
            visible = visible && low.y < clip.high.y && std::max(rect.high.y, low.y + node.text.y * scale) > clip.low.y;
            cut = low.x < clip.low.x || low.y < clip.low.y || rect.high.x > clip.high.x || rect.high.y > clip.high.y;
        }
        visibilities[entity]->visible = visible;
        layers[entity]->order = node.layer;
        if (cut) {
            components2d::Clip const clip{ node.clip->low, node.clip->high - node.clip->low };
            if (auto *own = find(clips, entity))
                *own = clip;
            else
                reg.emplace_component<components2d::Clip>(entity, clip);
        } else if (clips.contains(entity)) {
            reg.remove_component<components2d::Clip>(entity);
        }
        if (auto *opacity = find(opacities, entity))
            opacity->value = node.opacity;
        else if (node.opacity < 1.0f)
            reg.emplace_component<components2d::Opacity>(entity, node.opacity);

        glm::vec2 at = low;
        if (auto const *text = find(texts, entity)) {
            glm::vec2 const padding = box.padding * scale;
            glm::vec2 const inside = size - 2.0f * padding;
            float const share = text->align == components2d::Text::Align::Left ? 0.0f
                : text->align == components2d::Text::Align::Center ? 0.5f : 1.0f;
            at = glm::round(low + padding + glm::vec2(inside.x * share, (inside.y - node.text.y * scale) * 0.5f));
        }
        if (auto *sprite = find(sprites, entity); sprite && size.x > 0.0f && size.y > 0.0f)
            sprite->size = size / scale;
        if (auto *circle = find(circles, entity)) {
            circle->radius = std::min(size.x, size.y) * 0.5f / scale;
            at = low + size * 0.5f;
        }
        if (auto *rect2d = find(rects, entity)) {
            rect2d->size = size / scale;
            at = low + size * 0.5f;
        }
        node.point = at;
    }

    // At once, and the same as what TransformSystem will make of it: a frame
    // may have no tick before it's drawn.
    void move(Node const& node)
    {
        auto& global = *globals[node.entity];
        auto& transform = *transforms[node.entity];
        glm::vec3 local(node.point, 0.0f);
        // Bigger once: what is in it is with it.
        float grown = scale;
        if (node.parent != kNone) {
            local = glm::vec3((node.point - nodes[node.parent].point) / scale, 0.0f);
            grown = 1.0f;
        } else if (global._parent && reg.is_entity_valid(*global._parent)) {
            if (auto const *other = find(globals, *global._parent))
                local -= other->get_position();
        }
        if (transform.get_local_position() != local)
            transform.set_local_position(local);
        if (glm::vec3 const size(grown, grown, 1.0f); transform.get_local_scale() != size)
            transform.set_local_scale(size);
        global.matrix = glm::mat4(1.0f);
        global.matrix[0][0] = global.matrix[1][1] = scale;
        global.matrix[3] = glm::vec4(node.point, 0.0f, 1.0f);
        // There at once: no blend from where it was (render interpolation).
        global.previous = global.matrix;
    }

    void lay_out()
    {
        complete();
        link();
        ui._kids.clear();
        ui._order.clear();
        gather(kNone);
        // What is in a loop of parents belongs to no window: hidden.
        for (Node const& node : nodes)
            if (!node.seen)
                visibilities[node.entity]->visible = false;

        for (std::size_t const index : ui._order)
            fill_text(nodes[index]);
        // A text that isn't wrapped is as wide as it is: known before the rest.
        for (std::size_t const index : ui._order)
            if (Label const *label = find(labels, nodes[index].entity); !label || !label->wrap)
                measure_text(nodes[index], 0.0f);
        measure(0);
        settle_size(0);
        measure(1);
        settle_size(1);
        for (std::size_t const index : ui._order) {
            Node& node = nodes[index];
            if (node.parent == kNone)
                node.position = window * box(index).anchor + box(index).offset - node.size * box(index).pivot;
            settle(index);
        }
        for (std::size_t const index : ui._order)
            move(nodes[index]);
    }
};

void Interface::layout(ecs::registry& reg, glm::vec2 window, float dt, bool editing)
{
    float scale = 1.0f;
    if (auto wanted = reg.resource<Scale>(); wanted.is_valid())
        scale = wanted->value = wanted->in(window);
    Tree{ *this, reg, window / scale, scale, dt, editing }.lay_out();
    find_targets(reg);
    paint(reg, dt);
}

// What can be chosen: on the screen in front only.
void Interface::find_targets(ecs::registry& reg)
{
    auto& boxes = reg.get_components<Box>();
    auto& buttons = reg.get_components<Button>();
    auto& fields = reg.get_components<Field>();
    auto& backs = reg.get_components<Back>();
    auto& scrolls = reg.get_components<Scroll>();
    auto& bars = reg.get_components<ScrollBar>();
    auto& tracks = reg.get_components<Track>();

    std::optional<ecs::entity> const before = selected();
    if (before)
        _last.insert_or_assign(static_cast<std::size_t>(_targets[*_selected].root), *before);
    _targets.clear();
    _selected.reset();
    _over.reset();
    _scrolls.clear();
    _back.reset();

    auto const takes = [&](Node const& node) {
        return fields.contains(node.entity) || (buttons.contains(node.entity) && buttons[node.entity]->enabled);
    };
    auto const layer_of = [&](Node const& node) { return boxes[_nodes[node.root].entity]->layer; };
    std::optional<int> front;
    for (std::size_t const index : _order)
        if (Node const& node = _nodes[index]; takes(node) || backs.contains(node.entity) || scrolls.contains(node.entity))
            front = std::max(front.value_or(layer_of(node)), layer_of(node));
    if (!front)
        return;

    for (std::size_t const index : _order) {
        Node const& node = _nodes[index];
        if (layer_of(node) != *front)
            continue;
        Box const& box = *boxes[node.entity];
        Rect const whole{ box.rect_position, box.rect_position + box.rect_size };
        if (backs.contains(node.entity))
            _back.emplace(backs[node.entity]->action, node.entity);
        if (scrolls.contains(node.entity))
            _scrolls.push_back({ node.entity, node.clip ? Rect{ glm::max(whole.low, node.clip->low), glm::min(whole.high, node.clip->high) } : whole, std::nullopt,
                reg.get_components<ecs::GlobalTransform>()[node.entity]->matrix[0][0] });
        if (bars.contains(node.entity) && node.visible)
            for (ScrollArea& area : _scrolls)
                if (node.parent != kNone && _nodes[node.parent].entity == area.entity)
                    area.bar = whole;
        if (tracks.contains(node.entity) && node.button != kNone)
            for (Target& target : _targets)
                if (target.entity == _nodes[node.button].entity)
                    target.track = whole;
        if (!takes(node))
            continue;
        bool const is_field = fields.contains(node.entity);
        Rect shown = whole;
        if (node.clip) {
            shown.low = glm::max(shown.low, node.clip->low);
            shown.high = glm::min(shown.high, node.clip->high);
        }
        _targets.push_back({ node.entity, is_field, is_field || buttons[node.entity]->keyboard, whole.low, box.rect_size, node.layer,
            _nodes[node.root].entity, shown, node.scroll == kNone ? std::nullopt : std::optional(_nodes[node.scroll].entity), std::nullopt });
    }
    std::ranges::stable_sort(_targets, {}, [](Target const& target) { return std::tuple(target.position.y, target.position.x); });

    auto const take = [&](std::optional<ecs::entity> const& entity) {
        for (std::size_t i = 0; entity && !_selected && i < _targets.size(); ++i)
            if (_targets[i].entity == *entity && _targets[i].keyboard)
                _selected = i;
    };
    take(before);
    for (std::size_t i = 0; !_selected && i < _targets.size(); ++i)
        if (auto const last = _last.find(static_cast<std::size_t>(_targets[i].root)); last != _last.end())
            take(last->second);
    for (std::size_t i = 0; !_selected && i < _targets.size(); ++i)
        if (_targets[i].keyboard)
            _selected = i;
    for (std::size_t i = 0; i < _targets.size(); ++i)
        if (_targets[i].shown.holds(_cursor) && (!_over || _targets[i].layer >= _targets[*_over].layer))
            _over = i;
}

void Interface::paint(ecs::registry& reg, float dt)
{
    auto& buttons = reg.get_components<Button>();
    auto& highlights = reg.get_components<Highlight>();
    auto& bars = reg.get_components<Bar>();
    auto& texts = reg.get_components<components2d::Text>();
    auto& rects = reg.get_components<components2d::Rect>();
    auto& sprites = reg.get_components<components2d::Sprite>();
    auto const values = reg.resource<Values>();

    auto const current = selected();
    if (current)
        for (std::size_t i = _node_of[*current]; i != kNone; i = _nodes[i].parent)
            _nodes[i].chosen_in = true;
    // An arrow of the row selected, under the mouse.
    std::optional<ecs::entity> const pointed = _over && !_targets[*_over].keyboard ? std::optional(_targets[*_over].entity) : std::nullopt;

    for (std::size_t const index : _order) {
        Node const& node = _nodes[index];
        ecs::entity const entity = node.entity;
        auto const color = [&](renderer::Color const& wanted) {
            if (auto *rect = find(rects, entity))
                rect->color = wanted;
            else if (auto *text = find(texts, entity))
                text->color = wanted;
            else if (auto *sprite = find(sprites, entity))
                sprite->tint = wanted;
        };
        if (Highlight *highlight = find(highlights, entity)) {
            Button const *button = node.button == kNone ? nullptr : &*buttons[_nodes[node.button].entity];
            ecs::entity const around = button ? _nodes[node.button].entity : entity;
            bool const lit = button ? current == around || pointed == around : node.chosen_in;
            glm::vec4 const wanted = value_of(button && !button->enabled ? highlight->disabled
                    : button && _pressed == around ? highlight->pressed : lit ? highlight->selected : highlight->color);
            if (!highlight->known || dt < 0.0f || highlight->time <= 0.0f)
                highlight->shown = color_of(wanted);
            else
                highlight->shown = color_of(glm::mix(wanted, value_of(highlight->shown), std::exp(-4.0f * dt / highlight->time)));
            highlight->known = true;
            color(highlight->shown);
        } else if (Button const *button = find(buttons, entity)) {
            if (rects.contains(entity) || texts.contains(entity))
                color(current == entity || pointed == entity ? button->selected_color : button->color);
        } else if (Bar const *bar = find(bars, entity)) {
            if (auto *rect = find(rects, entity))
                rect->color = color_of(glm::mix(value_of(bar->empty_color), value_of(bar->full_color), ratio_of(*bar, *values.operator->().operator->())));
        }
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

// To the nearest one that way; up and down, around when there is none.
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
            if (along == 0 && apart > 0.0f)
                continue;
            float const cost = std::max(gap, 0.0f) + 2.0f * apart;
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
    if (best || around) {
        select(reg, best ? *best : *around);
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
    using input::KeyCode;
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

// Headless tests of the screens (ui::Interface): where boxes go, what the
// mouse and the keyboard do, the values shown. No window, no plugin loaded.
// Run with `./build.sh test` or ctest.
#include "components/GlobalTransform.hpp"
#include "components/NativeDescriptions.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "graphics/TextMetrics.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/InputEvents.hpp"
#include "scene/Scene.hpp"
#include "systems/TransformSystem.hpp"
#include "ui/Components.hpp"
#include "ui/Descriptions.hpp"
#include "ui/Interface.hpp"
#include "ui/Scale.hpp"
#include "ui/Values.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using input::KeyCode;
using Size = ui::Box::Size;

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(condition, ...)                                                   \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(condition)) {                                                     \
            ++g_failures;                                                       \
            std::printf("  FAILED %s:%d: %s\n    ", __FILE__, __LINE__, #condition); \
            std::printf(__VA_ARGS__);                                           \
            std::printf("\n");                                                  \
        }                                                                       \
    } while (0)

struct World {
    ecs::registry reg;
    ui::Interface interface;
    ui::Values *values;
    ui::Clicks *clicks;
    renderer::WindowInfo *window;

    World()
    {
        describe_native_components(reg);
        ui::describe_components(reg);
        reg.register_component<ecs::SceneObject>();
        values = &reg.emplace_resource<ui::Values>();
        clicks = &reg.emplace_resource<ui::Clicks>();
        window = &reg.emplace_resource<renderer::WindowInfo>(1000, 500, "test");
        // 10 pixels a character, as tall as its size.
        reg.emplace_resource<renderer::TextMetrics>().measure = [](components2d::Text const& text) {
            return glm::vec2(10.0f * static_cast<float>(text.content.size()), text.size);
        };
        reg.register_event<input::KeyEvent>(ecs::EventScope::Frame);
        reg.register_event<input::CursorMovedEvent>(ecs::EventScope::Frame);
        reg.register_event<input::MouseButtonEvent>(ecs::EventScope::Frame);
        reg.register_event<input::TextEvent>(ecs::EventScope::Frame);
        reg.register_event<input::MouseWheelEvent>(ecs::EventScope::Frame);
        reg.register_event<input::GamepadButtonEvent>(ecs::EventScope::Frame);
        reg.emplace_resource<ui::Scale>();
        reg.systems().add_system(std::make_unique<TransformSystem>());
        reg.systems().build_dependencies(false);
    }

    ecs::entity box(ui::Box box, std::optional<ecs::entity> parent = std::nullopt)
    {
        ecs::entity const e = reg.create_entity();
        reg.emplace_component<ui::Box>(e, box);
        if (parent)
            reg.emplace_component<ecs::GlobalTransform>(e)._parent = parent;
        return e;
    }
    ecs::entity button(std::string action, std::optional<ecs::entity> parent = std::nullopt, int layer = 0)
    {
        ecs::entity const e = box({ .width = Size::Pixels, .height = Size::Pixels, .size = { 100.0f, 40.0f }, .layer = layer }, parent);
        reg.emplace_component<ui::Button>(e).action = std::move(action);
        return e;
    }
    ecs::entity text(std::string content, ui::Box at = {}, std::optional<ecs::entity> parent = std::nullopt)
    {
        ecs::entity const e = box(at, parent);
        auto& text = reg.emplace_component<components2d::Text>(e);
        text.content = std::move(content);
        text.size = 20.0f;
        return e;
    }

    template<typename T>
    T& get(ecs::entity e) { return *reg.get_components<T>()[e]; }
    glm::vec2 drawn_at(ecs::entity e) { return get<ecs::GlobalTransform>(e).get_position(); }
    bool is_at(ecs::entity e, glm::vec2 position, glm::vec2 size)
    {
        ui::Box const& box = get<ui::Box>(e);
        return box.rect_position == position && box.rect_size == size;
    }

    // `dt`: of the interface, see Interface::layout.
    void frame(float dt = -1.0f)
    {
        interface.input(reg, dt);
        reg.run_tick(0.0f);
        interface.layout(reg, { static_cast<float>(window->width), static_cast<float>(window->height) }, dt);
        reg.run_graphics_systems(0.0f); // the events go
    }
    void press(KeyCode key)
    {
        reg.event<input::KeyEvent>()->send({ key, true });
        reg.event<input::KeyEvent>()->send({ key, false });
        frame();
    }
    void move(glm::vec2 to) { reg.event<input::CursorMovedEvent>()->send({ to.x, to.y }); }
    void click()
    {
        reg.event<input::MouseButtonEvent>()->send({ input::MouseButton::Left, true });
        frame();
    }
    void release()
    {
        reg.event<input::MouseButtonEvent>()->send({ input::MouseButton::Left, false });
        frame();
    }
    void press(input::GamepadButton button)
    {
        reg.event<input::GamepadButtonEvent>()->send({ button, true });
        reg.event<input::GamepadButtonEvent>()->send({ button, false });
        frame();
    }
    template<typename T>
    bool has(ecs::entity e) { return reg.get_components<T>().contains(e); }
    void type(std::u32string const& text)
    {
        for (char32_t const c : text)
            reg.event<input::TextEvent>()->send({ c });
        frame();
    }
    // The actions since last time.
    std::string taken()
    {
        std::string actions;
        for (auto const& click : clicks->take())
            actions += click.action + " ";
        return actions;
    }
};

#define AT(w, e) static_cast<double>((w).get<ui::Box>(e).rect_position.x), static_cast<double>((w).get<ui::Box>(e).rect_position.y), \
    static_cast<double>((w).get<ui::Box>(e).rect_size.x), static_cast<double>((w).get<ui::Box>(e).rect_size.y)

void test_places()
{
    World w;
    ecs::entity const screen = w.box({ .width = Size::Percent, .height = Size::Percent, .padding = { 20.0f, 10.0f } });
    w.reg.emplace_component<components2d::Rect>(screen);
    ecs::entity const title = w.text("title", { .anchor = { 0.5f, 0.0f }, .pivot = { 0.5f, 0.0f }, .offset = { 0.0f, 5.0f } }, screen);
    ecs::entity const corner = w.box({ .anchor = { 1.0f, 1.0f }, .pivot = { 1.0f, 1.0f }, .width = Size::Pixels,
        .height = Size::Percent, .size = { 60.0f, 50.0f } }, screen);
    w.frame();
    CHECK(w.is_at(screen, { 0, 0 }, { 1000, 500 }), "%g %g %g %g", AT(w, screen));
    CHECK(w.is_at(title, { 475, 15 }, { 50, 20 }), "%g %g %g %g", AT(w, title));
    CHECK(w.is_at(corner, { 920, 250 }, { 60, 240 }), "%g %g %g %g", AT(w, corner));
    CHECK(w.drawn_at(screen) == glm::vec2(500, 250) && w.get<components2d::Rect>(screen).size == glm::vec2(1000, 500), "its Rect isn't there");
    CHECK(w.drawn_at(title) == glm::vec2(475, 15), "its Text isn't there");
    CHECK(w.get<components2d::Layer>(title).order > w.get<components2d::Layer>(screen).order, "under its parent");

    // The same once TransformSystem went over it, attached as they are.
    w.reg.run_tick(0.0f);
    CHECK(w.drawn_at(title) == glm::vec2(475, 15) && w.drawn_at(screen) == glm::vec2(500, 250), "elsewhere after a tick");

    // The window resized, a text aligned on its point.
    w.window->width = 2000;
    w.get<components2d::Text>(title).align = components2d::Text::Align::Center;
    w.frame();
    CHECK(w.is_at(title, { 975, 15 }, { 50, 20 }), "%g %g %g %g", AT(w, title));
    CHECK(w.drawn_at(title) == glm::vec2(1000, 15), "not centered");

    // Hidden with what it's in.
    w.get<ui::Box>(screen).visible = false;
    w.frame();
    CHECK(!w.get<components2d::Visibility>(title).visible, "still there");

    // Each in the other: in no window, and no endless loop.
    w.get<ui::Box>(screen).visible = true;
    w.get<ecs::GlobalTransform>(screen)._parent = title;
    w.frame();
    CHECK(!w.get<components2d::Visibility>(screen).visible, "in a loop, and drawn");
}

void test_stacks()
{
    World w;
    ecs::entity const stack = w.box({ .anchor = { 0.5f, 0.5f }, .pivot = { 0.5f, 0.5f }, .padding = { 10.0f, 10.0f } });
    w.reg.emplace_component<ui::Stack>(stack).spacing = 5.0f;
    ecs::entity const wide = w.box({ .width = Size::Pixels, .height = Size::Pixels, .size = { 100.0f, 30.0f }, .order = 1 }, stack);
    ecs::entity const first = w.text("abc", {}, stack);
    ecs::entity const hidden = w.text("hidden", { .visible = false, .order = 1 }, stack);
    ecs::entity const whole = w.box({ .width = Size::Percent, .height = Size::Pixels, .size = { 100.0f, 10.0f }, .order = 2 }, stack);
    w.frame();
    // 120 wide, 10 + 20 + 5 + 30 + 5 + 10 + 10 tall, in the middle.
    CHECK(w.is_at(stack, { 440, 205 }, { 120, 90 }), "%g %g %g %g", AT(w, stack));
    CHECK(w.is_at(first, { 485, 215 }, { 30, 20 }), "%g %g %g %g", AT(w, first));
    CHECK(w.is_at(wide, { 450, 240 }, { 100, 30 }), "%g %g %g %g", AT(w, wide));
    CHECK(w.is_at(whole, { 450, 275 }, { 100, 10 }), "%g %g %g %g", AT(w, whole));
    CHECK(!w.get<components2d::Visibility>(hidden).visible, "shown");

    w.get<ui::Stack>(stack) = { ui::Stack::Direction::Row, ui::Stack::Align::End, 5.0f };
    w.get<ui::Box>(whole).visible = false;
    w.frame();
    CHECK(w.is_at(stack, { 422.0f, 225 }, { 156, 50 }) || w.is_at(stack, { 423.0f, 225 }, { 155, 50 }), "%g %g %g %g", AT(w, stack));
    CHECK(w.get<ui::Box>(first).rect_position.y == 245.0f && w.get<ui::Box>(wide).rect_position.y == 235.0f, "not aligned on the bottom");
}

void test_values()
{
    World w;
    w.values->set("kills", 12);
    w.values->set("time", 3.25f);
    w.values->set("name", "arena");
    CHECK(w.values->fill("{name}: {kills} in {time:1} s, {nothing} {") == "arena: 12 in 3.2 s, {nothing} {", "%s",
        w.values->fill("{name}: {kills} in {time:1} s, {nothing} {").c_str());
    CHECK(w.values->fill("{time:12}{}") == "{time:12}{}", "%s", w.values->fill("{time:12}{}").c_str());

    ecs::entity const label = w.text("", {});
    w.reg.emplace_component<ui::Label>(label).text = "{kills} kills";
    ecs::entity const bar = w.box({ .width = Size::Pixels, .height = Size::Pixels, .size = { 200.0f, 10.0f } });
    w.reg.emplace_component<components2d::Rect>(bar);
    w.reg.emplace_component<ui::Bar>(bar).value = "health";
    w.frame();
    CHECK(w.get<components2d::Text>(label).content == "12 kills" && w.is_at(label, { 0, 0 }, { 80, 20 }), "not filled in");
    CHECK(w.get<components2d::Rect>(bar).size.x == 200.0f, "not full without its value");
    w.values->set("health", 0.25);
    w.frame();
    CHECK(w.get<components2d::Rect>(bar).size.x == 50.0f && w.drawn_at(bar).x == 25.0f, "not a quarter, from the left");
    CHECK(w.get<components2d::Rect>(bar).color.r() == 0.75f, "not its color");
    w.values->set("health", 0);
    w.frame();
    CHECK(!w.get<components2d::Visibility>(bar).visible, "still something");
}

void test_choosing()
{
    World w;
    ecs::entity const menu = w.box({ .width = Size::Percent, .height = Size::Percent });
    w.reg.emplace_component<ui::Stack>(menu);
    ecs::entity const play = w.button("play", menu);
    ecs::entity const off = w.button("off", menu);
    ecs::entity const quit = w.button("quit", menu);
    w.get<ui::Button>(off).enabled = false;
    w.reg.emplace_component<components2d::Rect>(play);
    w.frame();
    CHECK(w.interface.selected() == play, "not the first one to begin with");
    CHECK(w.get<components2d::Rect>(play).color.value() == w.get<ui::Button>(play).selected_color.value(), "not lit");

    w.press(KeyCode::Down);
    CHECK(w.interface.selected() == quit, "not past the disabled one");
    CHECK(w.get<components2d::Rect>(play).color.value() == w.get<ui::Button>(play).color.value(), "still lit");
    w.press(KeyCode::S);
    CHECK(w.interface.selected() == play, "doesn't go round");
    w.press(KeyCode::Enter);
    CHECK(w.taken() == "play ", "Enter does nothing");

    // Stacked from the top: 40 each, 8 between.
    w.move({ 500.0f, 110.0f });
    w.frame();
    CHECK(w.interface.selected() == quit, "not under the mouse");
    w.press(KeyCode::Up);
    CHECK(w.interface.selected() == play, "the still mouse keeps the selection");
    w.click();
    CHECK(w.taken() == "quit ", "not clicked");
    w.move({ 500.0f, 60.0f });
    w.click();
    w.move({ 100.0f, 10.0f });
    w.click();
    CHECK(w.taken().empty(), "clicked a disabled one, or nothing");
    w.move({ 500.0f, 10.0f });
    w.window->cursor_mode = renderer::WindowInfo::CursorMode::Locked;
    w.click();
    CHECK(w.taken().empty(), "clicked with a locked cursor");
    w.window->cursor_mode = renderer::WindowInfo::CursorMode::Visible;

    // Another screen over it takes everything, until it goes.
    ecs::entity const front = w.box({ .width = Size::Percent, .height = Size::Percent, .layer = 50 });
    ecs::entity const ok = w.button("ok", front);
    w.frame();
    CHECK(w.interface.selected() == ok, "the one behind keeps the keyboard");
    w.move({ 500.0f, 10.0f });
    w.click();
    CHECK(w.taken().empty(), "clicked through");
    w.press(KeyCode::Enter);
    CHECK(w.taken() == "ok ", "not the one in front");
    w.reg.delete_entity(ok);
    w.reg.delete_entity(front);
    w.press(KeyCode::Enter);
    CHECK(w.taken().empty() && w.interface.selected() == quit, "chose what is gone, or forgot what was selected behind");
}

// Numbers are given again: another scene's button isn't the one selected.
void test_scene_change()
{
    World w;
    w.button("a");
    ecs::entity const b = w.button("b");
    w.get<ui::Box>(b).offset.y = 100.0f;
    w.reg.emplace_component<ecs::SceneObject>(b, 1u, 1u);
    w.frame();
    w.press(KeyCode::Down);
    CHECK(w.interface.selected() == b, "not selected");
    w.reg.delete_entity(b);
    ecs::entity const other = w.button("other");
    w.get<ui::Box>(other).offset.y = 100.0f;
    w.reg.emplace_component<ecs::SceneObject>(other, 2u, 1u);
    CHECK(static_cast<std::size_t>(other) == static_cast<std::size_t>(b), "the number isn't reused: this proves nothing");
    w.press(KeyCode::Enter);
    CHECK(w.taken() != "other ", "taken for the one before");
    CHECK(w.interface.selected() != other, "selected from the start");
}

void test_typing()
{
    World w;
    w.values->set("address", "host");
    ecs::entity const field = w.text("", {});
    w.reg.emplace_component<ui::Field>(field, ui::Field{ .value = "address", .action = "connect", .prefix = "To: ", .max_length = 8 });
    ecs::entity const back = w.button("back");
    w.get<ui::Box>(back).offset.y = 100.0f;
    w.frame();
    w.frame();
    CHECK(w.get<components2d::Text>(field).content == "To: host_", "%s", w.get<components2d::Text>(field).content.c_str());
    w.reg.event<input::KeyEvent>()->send({ KeyCode::S, true }); // the key of the letter typed
    w.type(U"sé€");
    CHECK(w.interface.selected() == field, "a letter moved the selection");
    CHECK(w.values->text("address") == "hostsé€", "%s", w.values->text("address").c_str());
    w.press(KeyCode::Backspace);
    CHECK(w.values->text("address") == "hostsé", "half a character left");
    w.type(U"123");
    CHECK(w.values->text("address") == "hostsé12", "too long: %s", w.values->text("address").c_str());
    w.press(KeyCode::Enter);
    CHECK(w.taken() == "connect ", "Enter doesn't send it");
    // Still typed with a button selected: there is only one field.
    w.press(KeyCode::Down);
    w.press(KeyCode::Backspace);
    CHECK(w.interface.selected() == back && w.values->text("address") == "hostsé1", "%s", w.values->text("address").c_str());
}

// Laid out for a window of 1000 x 500, drawn in others.
void test_scale()
{
    World w;
    w.reg.resource<ui::Scale>()->reference = { 1000.0f, 500.0f };
    ecs::entity const panel = w.box({ .anchor = { 1.0f, 0.5f }, .pivot = { 1.0f, 0.5f }, .offset = { -10.0f, 0.0f }, .width = Size::Pixels, .height = Size::Pixels, .size = { 200.0f, 100.0f } });
    w.reg.emplace_component<components2d::Rect>(panel);
    ecs::entity const text = w.text("four", { .anchor = { 0.5f, 0.5f }, .pivot = { 0.5f, 0.5f } }, panel);
    w.frame();
    CHECK(w.is_at(panel, { 790, 200 }, { 200, 100 }) && w.is_at(text, { 870, 240 }, { 40, 20 }), "%g %g %g %g", AT(w, panel));
    w.window->width = 2000;
    w.window->height = 1000;
    w.frame();
    CHECK(w.is_at(panel, { 1580, 400 }, { 400, 200 }), "%g %g %g %g", AT(w, panel));
    CHECK(w.is_at(text, { 1740, 480 }, { 80, 40 }) && w.drawn_at(text) == glm::vec2(1740, 480), "%g %g %g %g", AT(w, text));
    // The renderer makes it bigger: its own size stays the scene's.
    CHECK(w.get<components2d::Rect>(panel).size == glm::vec2(200, 100) && w.get<components2d::Text>(text).size == 20.0f
        && w.get<ecs::GlobalTransform>(text).get_scale().x == 2.0f && w.reg.resource<ui::Scale>()->value == 2.0f, "its size was changed");
    // The same once TransformSystem went over it: bigger once, not twice.
    w.reg.run_tick(0.0f);
    CHECK(w.drawn_at(text) == glm::vec2(1740, 480) && w.get<ecs::GlobalTransform>(text).get_scale().x == 2.0f, "elsewhere after a tick");
    // Wider: as tall as before, more room on the sides.
    w.window->width = 4000;
    w.frame();
    CHECK(w.is_at(panel, { 3580, 400 }, { 400, 200 }), "%g %g %g %g", AT(w, panel));
    w.window->width = 1500;
    w.window->height = 750;
    w.frame();
    CHECK(w.is_at(panel, { 1185, 300 }, { 300, 150 }), "%g %g %g %g", AT(w, panel));
}

void test_wrapping()
{
    World w;
    ecs::entity const column = w.box({ .width = Size::Pixels, .size = { 120.0f, 0.0f }, .padding = { 10.0f, 5.0f } });
    w.reg.emplace_component<ui::Stack>(column).align = ui::Stack::Align::Start;
    ecs::entity const text = w.text("", { .width = Size::Percent }, column);
    w.reg.emplace_component<ui::Label>(text, ui::Label{ .text = "one two three {n}\nseven", .wrap = true });
    ecs::entity const under = w.text("under", {}, column);
    w.values->set("n", "extraordinary");
    w.frame();
    // 10 letters a line at most.
    CHECK(w.get<components2d::Text>(text).content == "one two\nthree\nextraordinary\nseven", "%s", w.get<components2d::Text>(text).content.c_str());
    w.values->set("n", "4");
    w.frame();
    CHECK(w.get<components2d::Text>(text).content == "one two\nthree 4\nseven", "%s", w.get<components2d::Text>(text).content.c_str());
    CHECK(w.get<ui::Box>(under).rect_position.y == 5.0f + 20.0f + 8.0f, "what is under it doesn't move: %g", static_cast<double>(w.get<ui::Box>(under).rect_position.y));
    w.get<ui::Box>(column).size.x = 400.0f;
    w.frame();
    CHECK(w.get<components2d::Text>(text).content == "one two three 4\nseven", "%s", w.get<components2d::Text>(text).content.c_str());
    // Another font under the same name: measured again.
    auto metrics = w.reg.resource<renderer::TextMetrics>();
    metrics->measure = [](components2d::Text const& one) { return glm::vec2(100.0f * static_cast<float>(one.content.size()), one.size * 2.0f); };
    w.frame();
    CHECK(w.get<ui::Box>(under).rect_size.x == 50.0f, "measured for nothing");
    ++metrics->version;
    w.frame();
    CHECK(w.get<ui::Box>(under).rect_size == glm::vec2(500, 40) && w.get<components2d::Text>(text).content == "one\ntwo\nthree\n4\nseven", "still as before");
}

void test_when()
{
    World w;
    ecs::entity const main = w.box({ .width = Size::Percent, .height = Size::Percent });
    w.reg.emplace_component<ui::When>(main, ui::When{ .value = "screen", .equals = "main" });
    ecs::entity const other = w.box({ .width = Size::Percent, .height = Size::Percent });
    w.reg.emplace_component<ui::When>(other, ui::When{ .value = "screen", .equals = "options" });
    ecs::entity const news = w.text("news", {}, main);
    w.reg.emplace_component<ui::When>(news).value = "news";
    w.values->set("screen", "main");
    w.frame();
    CHECK(w.get<components2d::Visibility>(main).visible && !w.get<components2d::Visibility>(other).visible && !w.get<components2d::Visibility>(news).visible, "not the main one alone");
    w.values->set("screen", "options");
    w.values->set("news", "some");
    w.frame();
    CHECK(!w.get<components2d::Visibility>(main).visible && w.get<components2d::Visibility>(other).visible && !w.get<components2d::Visibility>(news).visible, "not the options alone");
    // Edited: all there is.
    w.interface.layout(w.reg, { 1000.0f, 500.0f }, 0.0f, true);
    w.get<ui::Box>(main).visible = true;
    w.interface.layout(w.reg, { 1000.0f, 500.0f }, 0.0f, true);
    CHECK(w.get<components2d::Visibility>(main).visible && w.get<components2d::Visibility>(other).visible, "one can't be edited");
}

void test_looks()
{
    using renderer::Color;
    World w;
    Color const dark(0.0f, 0.0f, 0.0f), light(1.0f, 1.0f, 1.0f), red(1.0f, 0.0f, 0.0f), grey(0.5f, 0.5f, 0.5f);
    ecs::entity const first = w.button("first");
    w.reg.emplace_component<components2d::Rect>(first);
    w.reg.emplace_component<ui::Highlight>(first, ui::Highlight{ .color = dark, .selected = light, .pressed = red, .disabled = grey, .time = 0.0f });
    ecs::entity const title = w.text("title", {}, first);
    w.reg.emplace_component<ui::Highlight>(title, ui::Highlight{ .color = light, .selected = dark, .pressed = red, .disabled = grey, .time = 0.2f });
    ecs::entity const second = w.button("second");
    w.get<ui::Box>(second).offset.y = 100.0f;
    w.frame();
    CHECK(w.get<components2d::Rect>(first).color.value() == light.value() && w.get<components2d::Text>(title).color.value() == dark.value(), "not lit");
    // Little by little, in the time asked for.
    w.reg.event<input::KeyEvent>()->send({ KeyCode::Down, true });
    w.reg.event<input::KeyEvent>()->send({ KeyCode::Down, false });
    w.frame(0.02f);
    float const gone = w.get<components2d::Text>(title).color.r();
    CHECK(w.interface.selected() == second && gone > 0.1f && gone < 0.8f && w.get<components2d::Rect>(first).color.r() == 0.0f, "at %g", static_cast<double>(gone));
    for (int i = 0; i < 20; ++i)
        w.frame(0.02f);
    CHECK(w.get<components2d::Text>(title).color.r() > 0.98f, "never there");
    w.move({ 50.0f, 20.0f });
    w.click();
    CHECK(w.get<components2d::Rect>(first).color.value() == red.value(), "not held down");
    w.release();
    CHECK(w.get<components2d::Rect>(first).color.value() == light.value(), "still held down");
    w.get<ui::Button>(first).enabled = false;
    w.frame();
    CHECK(w.get<components2d::Rect>(first).color.value() == grey.value() && w.get<components2d::Text>(title).color.value() == grey.value(), "not disabled");

    // A screen that comes, with what is in it, and goes.
    ecs::entity const screen = w.box({ .width = Size::Percent, .height = Size::Percent, .visible = false, .layer = 10 });
    w.reg.emplace_component<ui::Appear>(screen, ui::Appear{ .from = { 0.0f, 40.0f }, .time = 0.2f });
    ecs::entity const in_it = w.text("in", {}, screen);
    w.frame(0.02f);
    CHECK(!w.has<components2d::Opacity>(in_it), "faded while hidden");
    w.get<ui::Box>(screen).visible = true;
    w.frame(0.05f);
    float const opacity = w.has<components2d::Opacity>(in_it) ? w.get<components2d::Opacity>(in_it).value : 1.0f;
    CHECK(opacity > 0.2f && opacity < 0.9f && w.get<ui::Box>(in_it).rect_position.y > 5.0f, "%g, at %g", static_cast<double>(opacity), static_cast<double>(w.get<ui::Box>(in_it).rect_position.y));
    w.frame(0.2f);
    CHECK(w.get<components2d::Opacity>(in_it).value == 1.0f && w.get<ui::Box>(in_it).rect_position.y == 0.0f, "not there in time");
    w.get<ui::Box>(screen).visible = false;
    w.frame(0.02f);
    w.get<ui::Box>(screen).visible = true;
    w.frame(0.02f);
    CHECK(w.get<components2d::Opacity>(in_it).value < 0.5f, "there at once the second time");
    w.get<ui::Box>(screen).opacity = 0.5f;
    w.frame(1.0f);
    CHECK(w.get<components2d::Opacity>(in_it).value == 0.5f, "%g", static_cast<double>(w.get<components2d::Opacity>(in_it).value));

    // A picture as big as its box.
    ecs::entity const icon = w.box({ .width = Size::Pixels, .height = Size::Pixels, .size = { 32.0f, 24.0f } });
    w.reg.emplace_component<components2d::Sprite>(icon);
    w.frame();
    CHECK(w.get<components2d::Sprite>(icon).size == glm::vec2(32, 24), "not its box's size");
}

void test_controls()
{
    World w;
    ecs::entity const column = w.box({});
    w.reg.emplace_component<ui::Stack>(column);
    // Its track is its right half.
    ecs::entity const volume = w.button("volume", column);
    w.reg.emplace_component<ui::Slider>(volume, ui::Slider{ .value = "volume", .min = 0.0f, .max = 10.0f, .step = 1.0f });
    ecs::entity const track = w.box({ .anchor = { 0.5f, 0.0f }, .width = Size::Pixels, .height = Size::Pixels, .size = { 50.0f, 40.0f } }, volume);
    w.reg.emplace_component<ui::Track>(track);
    ecs::entity const full = w.box({ .width = Size::Percent, .height = Size::Percent }, track);
    w.reg.emplace_component<components2d::Rect>(full);
    w.reg.emplace_component<ui::Bar>(full, ui::Bar{ .value = "volume", .min = 0.0f, .max = 10.0f });
    ecs::entity const knob = w.box({ .anchor = { 1.0f, 0.5f }, .pivot = { 0.5f, 0.5f }, .width = Size::Pixels, .height = Size::Pixels, .size = { 10.0f, 10.0f } }, full);
    ecs::entity const lights = w.button("", column);
    w.reg.emplace_component<ui::Toggle>(lights).value = "lights";
    ecs::entity const mode = w.button("", column);
    w.reg.emplace_component<ui::Choice>(mode, ui::Choice{ .previous = "mode-", .next = "mode+" });
    ecs::entity const arrow = w.button("mode-", mode);
    w.get<ui::Box>(arrow).size = { 20.0f, 40.0f };
    w.get<ui::Button>(arrow).keyboard = false;
    w.values->set("volume", 5);
    w.frame();
    CHECK(w.get<components2d::Rect>(full).size.x == 25.0f && w.get<ui::Box>(knob).rect_position.x == 70.0f, "half full: %g", static_cast<double>(w.get<components2d::Rect>(full).size.x));
    w.press(KeyCode::Right);
    CHECK(w.values->number("volume") == 6.0 && w.taken() == "volume ", "%g", w.values->number("volume"));
    w.press(input::GamepadButton::Left);
    w.press(KeyCode::Left);
    CHECK(w.values->number("volume") == 4.0, "%g", w.values->number("volume"));
    w.taken();
    // Held down, it goes on.
    w.reg.event<input::KeyEvent>()->send({ KeyCode::Left, true });
    for (int i = 0; i < 60; ++i)
        w.frame(0.02f);
    CHECK(w.values->number("volume") == 0.0 && w.get<components2d::Visibility>(knob).visible && !w.get<components2d::Visibility>(full).visible, "%g", w.values->number("volume"));
    w.reg.event<input::KeyEvent>()->send({ KeyCode::Left, false });
    // The mouse: where it goes down, then wherever it goes, even out of it.
    w.move({ 65.0f, 20.0f });
    w.click();
    CHECK(w.values->number("volume") == 3.0, "%g", w.values->number("volume"));
    w.move({ 300.0f, 300.0f });
    w.frame();
    CHECK(w.values->number("volume") == 10.0, "%g", w.values->number("volume"));
    w.release();
    w.move({ 60.0f, 20.0f });
    w.frame();
    CHECK(w.values->number("volume") == 10.0, "still held");
    w.taken();

    w.press(KeyCode::Down);
    w.press(KeyCode::Enter);
    CHECK(w.interface.selected() == lights && w.values->text("lights") == "1", "not on");
    w.press(input::GamepadButton::South);
    CHECK(w.values->text("lights").empty(), "not off");
    w.press(KeyCode::Down);
    w.press(KeyCode::Left);
    w.press(KeyCode::Right);
    w.press(KeyCode::Enter);
    CHECK(w.interface.selected() == mode && w.taken() == "mode- mode+ mode+ ", "not chosen");
    // On its arrow, the row is selected and the arrow clicked.
    w.press(KeyCode::Up);
    w.move({ 10.0f, 120.0f });
    w.click();
    CHECK(w.interface.selected() == mode && w.taken() == "mode- ", "not its arrow");
}

void test_ways()
{
    World w;
    // Two columns: a, b, c and d, e across from a and c.
    auto const at = [&](char const *name, glm::vec2 place) {
        ecs::entity const e = w.button(name);
        w.get<ui::Box>(e).offset = place;
        return e;
    };
    ecs::entity const a = at("a", { 0.0f, 0.0f }), b = at("b", { 0.0f, 50.0f }), c = at("c", { 0.0f, 100.0f });
    ecs::entity const d = at("d", { 200.0f, 5.0f }), e = at("e", { 200.0f, 100.0f });
    w.reg.emplace_component<ui::Back>(b).action = "back";
    w.frame();
    auto const goes = [&](KeyCode key, ecs::entity to, char const *what) {
        w.press(key);
        CHECK(w.interface.selected() == to, "%s", what);
    };
    goes(KeyCode::Down, b, "not down the column");
    goes(KeyCode::Down, c, "not down the column twice");
    goes(KeyCode::Right, e, "not across");
    goes(KeyCode::Up, d, "not up the other one");
    goes(KeyCode::Up, e, "not around it");
    goes(KeyCode::Down, d, "not back around");
    goes(KeyCode::Left, a, "not back across");
    goes(KeyCode::Left, a, "somewhere else on the left");
    goes(KeyCode::Up, c, "not around the first one");
    goes(KeyCode::Tab, e, "not the next one");
    w.reg.event<input::KeyEvent>()->send({ KeyCode::LeftShift, true });
    goes(KeyCode::Tab, c, "not the one before");
    w.press(KeyCode::Escape);
    w.press(input::GamepadButton::East);
    CHECK(w.taken() == "back back ", "no way back");
}

void test_scroll()
{
    World w;
    ecs::entity const list = w.box({ .offset = { 0.0f, 50.0f }, .width = Size::Pixels, .height = Size::Pixels, .size = { 120.0f, 200.0f } });
    w.reg.emplace_component<ui::Scroll>(list).step = 50.0f;
    w.reg.emplace_component<ui::Stack>(list, ui::Stack{ .spacing = 0.0f });
    std::vector<ecs::entity> lines;
    for (int i = 0; i < 10; ++i)
        lines.push_back(w.button("line" + std::to_string(i), list));
    ecs::entity const bar = w.box({ .anchor = { 1.0f, 0.0f }, .pivot = { 1.0f, 0.0f }, .width = Size::Pixels, .size = { 6.0f, 0.0f } }, list);
    w.reg.emplace_component<ui::ScrollBar>(bar);
    w.frame();
    // 400 tall, half of it seen.
    CHECK(w.is_at(lines[0], { 10, 50 }, { 100, 40 }) && w.get<components2d::Visibility>(lines[4]).visible && !w.get<components2d::Visibility>(lines[5]).visible, "not cut");
    CHECK(!w.has<components2d::Clip>(lines[0]) && w.is_at(bar, { 114, 50 }, { 6, 100 }), "%g %g %g %g", AT(w, bar));
    w.move({ 50.0f, 100.0f });
    w.reg.event<input::MouseWheelEvent>()->send({ 0.0f, -1.0f });
    w.frame();
    CHECK(w.is_at(lines[1], { 10, 40 }, { 100, 40 }) && w.is_at(bar, { 114, 75 }, { 6, 100 }), "%g %g %g %g", AT(w, lines[1]));
    CHECK(w.has<components2d::Clip>(lines[1]) && w.get<components2d::Clip>(lines[1]).position == glm::vec2(0, 50) && w.get<components2d::Clip>(lines[1]).size == glm::vec2(120, 200), "not cut at the top");
    // What is cut isn't clicked.
    w.move({ 50.0f, 45.0f });
    w.click();
    w.release();
    CHECK(w.taken().empty(), "clicked out of sight");

    // The keyboard brings what it selects.
    w.move({ 50.0f, 100.0f });
    w.frame();
    for (int i = 0; i < 9; ++i)
        w.press(KeyCode::Down);
    CHECK(w.interface.selected() == lines[0] || w.get<components2d::Visibility>(*w.interface.selected()).visible, "selected out of sight");
    while (w.interface.selected() != lines[9])
        w.press(KeyCode::Down);
    CHECK(w.get<ui::Scroll>(list).offset == 200.0f && w.is_at(lines[9], { 10, 210 }, { 100, 40 }), "%g", static_cast<double>(w.get<ui::Scroll>(list).offset));
    w.press(KeyCode::Home);
    CHECK(w.get<ui::Scroll>(list).offset == 0.0f, "not back to the top");
    w.press(input::GamepadButton::RightShoulder);
    CHECK(w.get<ui::Scroll>(list).offset == 160.0f, "%g", static_cast<double>(w.get<ui::Scroll>(list).offset));
    w.press(KeyCode::Home);

    // Its bar, pulled.
    w.move({ 116.0f, 60.0f });
    w.click();
    w.move({ 116.0f, 110.0f });
    w.frame();
    CHECK(w.get<ui::Scroll>(list).offset == 100.0f && w.taken().empty(), "%g", static_cast<double>(w.get<ui::Scroll>(list).offset));
    w.release();

    // All of it seen: no bar.
    w.get<ui::Box>(list).size.y = 420.0f;
    w.frame();
    CHECK(!w.get<components2d::Visibility>(bar).visible && w.get<ui::Scroll>(list).offset == 0.0f, "a bar for nothing");

    // By itself, until it is touched, and from the top each time.
    w.get<ui::Box>(list).size.y = 200.0f;
    w.get<ui::Scroll>(list).speed = 100.0f;
    w.get<ui::Scroll>(list).held = false;
    w.frame(0.5f);
    w.frame(0.5f);
    CHECK(w.get<ui::Scroll>(list).offset == 100.0f, "%g", static_cast<double>(w.get<ui::Scroll>(list).offset));
    w.reg.event<input::KeyEvent>()->send({ KeyCode::PageUp, true });
    w.frame(0.01f);
    float const held = w.get<ui::Scroll>(list).offset;
    w.frame(0.5f);
    CHECK(held < 100.0f && w.get<ui::Scroll>(list).offset == held, "goes on by itself");
    w.get<ui::Box>(list).visible = false;
    w.frame(0.1f);
    w.get<ui::Box>(list).visible = true;
    w.frame(0.1f);
    CHECK(std::abs(w.get<ui::Scroll>(list).offset - 10.0f) < 0.01f, "not from the top");
}

// A text is measured when it is shown, and once.
void test_hidden()
{
    World w;
    int measured = 0;
    w.reg.resource<renderer::TextMetrics>()->measure = [&measured](components2d::Text const& text) {
        ++measured;
        return glm::vec2(10.0f * static_cast<float>(text.content.size()), text.size);
    };
    ecs::entity const screen = w.box({ .visible = false });
    ecs::entity const text = w.text("", {}, screen);
    w.reg.emplace_component<ui::Label>(text).text = "{n}";
    w.values->set("n", 1);
    w.frame();
    CHECK(measured == 0, "%d measured", measured);
    w.get<ui::Box>(screen).visible = true;
    w.frame();
    w.frame();
    CHECK(measured == 1, "%d measured", measured);
    w.values->set("n", 22);
    w.frame();
    CHECK(measured == 2 && w.get<ui::Box>(text).rect_size.x == 20.0f, "%d measured", measured);
}

}

int main(int argc, char **argv)
{
    if (argc > 1 && (!std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h"))) {
        std::printf("usage: %s\nTests the screens without a window.\nExample: ctest --test-dir build-tests -R ui\n", argv[0]);
        return 0;
    }
    struct Test {
        char const *name;
        void (*run)();
    };
    Test const tests[] = {
        { "where boxes go", test_places },
        { "stacks", test_stacks },
        { "values", test_values },
        { "choosing a button", test_choosing },
        { "another scene", test_scene_change },
        { "typing", test_typing },
        { "bigger windows", test_scale },
        { "lines of text", test_wrapping },
        { "what a value shows", test_when },
        { "colors and fading", test_looks },
        { "sliders, toggles, choices", test_controls },
        { "around with the keys", test_ways },
        { "scrolling", test_scroll },
        { "what is hidden costs nothing", test_hidden },
    };
    for (auto const& test : tests) {
        int const before = g_failures;
        test.run();
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

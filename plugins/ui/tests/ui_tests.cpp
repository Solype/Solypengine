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
#include "ui/Values.hpp"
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

    void frame()
    {
        interface.input(reg);
        reg.run_tick(0.0f);
        interface.layout(reg, { static_cast<float>(window->width), static_cast<float>(window->height) });
        reg.run_graphics_systems(0.0f); // the events go
    }
    void press(KeyCode key)
    {
        reg.event<input::KeyEvent>()->send({ key, true });
        frame();
    }
    void move(glm::vec2 to) { reg.event<input::CursorMovedEvent>()->send({ to.x, to.y }); }
    void click()
    {
        reg.event<input::MouseButtonEvent>()->send({ input::MouseButton::Left, true });
        frame();
    }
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
    CHECK(w.taken().empty() && w.interface.selected() == play, "chose what is gone");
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
    };
    for (auto const& test : tests) {
        int const before = g_failures;
        test.run();
        std::printf("%s %s\n", g_failures == before ? "[ ok ]" : "[FAIL]", test.name);
    }
    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

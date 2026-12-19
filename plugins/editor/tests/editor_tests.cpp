// Headless tests of the editor: the whole EditorSystem, driven by the
// mouse and the keyboard through renderer::UiOverlay as a renderer would.
// No window, no renderer, no game started. Run with ctest.
#include "components/Collider3D.hpp"
#include "components/GlobalTransform.hpp"
#include "components/NativeDescriptions.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "ecs/EngineState.hpp"
#include "editor/EditorSystem.hpp"
#include "editor/EntityField.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/UiOverlay.hpp"
#include "graphics/WindowInfo.hpp"
#include "graphics/components3d.hpp"
#include "physics/Descriptions.hpp"
#include "scenes/Scenes.hpp"
#include "systems/TransformSystem.hpp"
#include "ui/Components.hpp"
#include "ui/Descriptions.hpp"
#include "ui/Interface.hpp"
#include "ui/Values.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>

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

using CursorMode = renderer::WindowInfo::CursorMode;

constexpr float kWidth = 1280.0f;
constexpr float kHeight = 720.0f;

struct World {
    ecs::registry reg;
    renderer::UiOverlay *overlay;
    renderer::CameraView *view;
    ecs::EngineState *state;
    renderer::WindowInfo *window;
    renderer::CameraView game_view;

    explicit World(bool standalone = false)
    {
        // A layout left by another run would move the panels.
        std::filesystem::remove("editor.ini");
        describe_native_components(reg);
        physics::describe_components(reg);
        ui::describe_components(reg);
        reg.emplace_resource<ui::Values>();
        reg.emplace_resource<ui::Clicks>();
        reg.register_component<ecs::SceneObject>();
        reg.emplace_resource<assets::AssetStore>();
        reg.emplace_resource<renderer::SceneOccluders>();
        reg.emplace_resource<ecs::SceneDraft>();
        overlay = &reg.emplace_resource<renderer::UiOverlay>();
        view = &reg.emplace_resource<renderer::CameraView>();
        state = &reg.emplace_resource<ecs::EngineState>();
        window = &reg.emplace_resource<renderer::WindowInfo>(1280, 720, "test");
        overlay->supported = true;
        overlay->display_size = { kWidth, kHeight };
        overlay->input.cursor = { kWidth * 0.5f, kHeight * 0.5f };
        state->unscaled_delta_time = 1.0f / 60.0f;

        // The player's: 200 away, looking down at the origin.
        components3d::Camera camera;
        camera.distance = 200.0f;
        camera.pitch = 30.0f;
        ecs::GlobalTransform global;
        global.matrix = glm::mat4(1.0f);
        game_view = renderer::camera_view(camera, global, kWidth, kHeight);
        *view = game_view;

        reg.systems().add_system(std::make_unique<TransformSystem>());
        reg.systems().add_system(std::make_unique<editor::EditorSystem>(reg, standalone));
        reg.systems().build_dependencies();
    }

    ecs::entity place(glm::vec3 position, std::optional<ecs::entity> parent = std::nullopt)
    {
        ecs::entity const e = reg.create_entity();
        reg.emplace_component<ecs::Transform>(e).set_local_position(position);
        reg.emplace_component<ecs::GlobalTransform>(e, ecs::GlobalTransform{ parent, glm::mat4(1.0f) });
        return e;
    }

    ecs::entity crate(glm::vec3 position, std::optional<ecs::entity> parent = std::nullopt)
    {
        ecs::entity const e = place(position, parent);
        reg.emplace_component<components3d::Cuboid>(e).size = { 20.0f, 20.0f, 20.0f };
        return e;
    }

    // A game with two scenes, the first one open, both empty.
    ecs::Scene& scenes()
    {
        std::filesystem::create_directories("editor_tests_files");
        for (char const *name : { "level", "other" })
            std::ofstream(std::string("editor_tests_files/") + name + ".json") << R"({ "version": 1, "entities": [] })";
        reg.emplace_resource<scenes::Settings>().directory = "editor_tests_files";
        reg.emplace_resource<scenes::Scenes>().begin(reg, "level", "level");
        return *reg.resource<scenes::Scenes>()->active();
    }

    ecs::Transform& transform(ecs::entity e) { return *reg.get_components<ecs::Transform>()[e]; }

    // One frame, then what the renderer does of it.
    void frame(int count = 1)
    {
        for (int i = 0; i < count; ++i) {
            reg.run_tick(0.0f);
            reg.run_update_systems(0.0f);
            overlay->input.keys.clear();
            overlay->input.buttons.clear();
            overlay->input.text.clear();
            overlay->input.wheel = 0.0f;
            overlay->input.cursor_delta = { 0.0f, 0.0f };

            *view = overlay->camera.value_or(game_view);
            auto& occluders = *reg.resource<renderer::SceneOccluders>().operator->().operator->();
            occluders.clear();
            auto& cuboids = reg.get_components<components3d::Cuboid>();
            for (std::size_t const id : cuboids.used_indices())
                occluders.boxes.push_back({ id, glm::inverse(renderer::cuboid_render_matrix(
                    *reg.get_components<ecs::GlobalTransform>()[id], *cuboids[id])) });
        }
    }

    void key(input::KeyCode code, bool pressed) { overlay->input.keys.push_back({ code, pressed }); }
    void tap(input::KeyCode code)
    {
        key(code, true);
        frame();
        key(code, false);
        frame(2);
    }
    void button(input::MouseButton which, bool pressed) { overlay->input.buttons.push_back({ which, pressed }); }

    glm::vec2 pixel(glm::vec3 point) const { return view->world_to_screen(point)->position; }

    void hover(glm::vec2 at)
    {
        overlay->input.cursor = at;
        frame(2);
    }
    void click(glm::vec2 at)
    {
        hover(at);
        button(input::MouseButton::Left, true);
        frame(2);
        button(input::MouseButton::Left, false);
        frame(2);
    }
    // The gizmo's handle along `axis`, pulled away from `center`.
    void pull(glm::vec3 center, glm::vec3 axis)
    {
        glm::vec2 const origin = pixel(center);
        float const reach = 45.0f / glm::length(pixel(center + glm::vec3{ 0.0f, 0.0f, 1.0f }) - origin);
        glm::vec2 const handle = pixel(center + axis * reach) - origin;
        drag(origin + handle, handle);
    }
    void drag(glm::vec2 from, glm::vec2 by)
    {
        hover(from);
        button(input::MouseButton::Left, true);
        frame(2);
        for (int i = 1; i <= 10; ++i) {
            overlay->input.cursor = from + by * (static_cast<float>(i) / 10.0f);
            frame();
        }
        button(input::MouseButton::Left, false);
        frame(2);
    }
};

bool near(glm::vec3 a, glm::vec3 b, float tolerance = 0.01f)
{
    return glm::length(a - b) < tolerance;
}

void test_modes()
{
    World w;
    w.crate({ 0.0f, 0.0f, 0.0f });
    w.frame(2);
    CHECK(!w.overlay->camera && !w.state->frozen, "something happens before F1");

    w.tap(input::KeyCode::F1);
    CHECK(w.state->frozen && w.overlay->capture_mouse && w.overlay->capture_keyboard, "not editing");
    CHECK(w.overlay->hide_2d, "the HUD is in the way");
    CHECK(w.state->editing == false, "the game is running, only paused");
    CHECK(!w.overlay->draws.empty(), "nothing drawn");
    CHECK(w.overlay->camera && near(w.overlay->camera->eye, w.game_view.eye)
        && near(w.overlay->camera->forward, w.game_view.forward), "doesn't start where the game's camera is");

    // Flying: forward, the cursor locked, then left where it is.
    glm::vec3 const start = w.overlay->camera->eye;
    glm::vec3 const forward = w.overlay->camera->forward;
    w.button(input::MouseButton::Right, true);
    w.frame(2);
    CHECK(w.window->effective_cursor_mode() == CursorMode::Locked, "cursor free while looking");
    w.key(input::KeyCode::W, true);
    w.frame(30);
    w.key(input::KeyCode::W, false);
    w.frame(2);
    glm::vec3 const flown = w.overlay->camera->eye - start;
    CHECK(glm::length(flown) > 50.0f && glm::dot(glm::normalize(flown), forward) > 0.999f, "flew %f", glm::length(flown));
    w.overlay->input.cursor_delta = { 100.0f, 0.0f };
    w.frame();
    CHECK(glm::dot(w.overlay->camera->forward, w.game_view.right) > 0.1f, "the mouse to the right doesn't look right");
    w.button(input::MouseButton::Right, false);
    w.frame(2);
    CHECK(w.window->effective_cursor_mode() == CursorMode::Visible, "cursor still locked");

    glm::vec3 const left_at = w.overlay->camera->eye;
    w.tap(input::KeyCode::F2);
    CHECK(!w.overlay->camera && !w.overlay->hide_2d && !w.overlay->hide_fog && !w.state->frozen
        && !w.overlay->capture_mouse && !w.window->cursor_override, "not playing");
    w.tap(input::KeyCode::F2);
    CHECK(w.overlay->camera && near(w.overlay->camera->eye, left_at), "the camera wasn't left where it was");

    w.tap(input::KeyCode::F1);
    CHECK(!w.overlay->camera && !w.state->frozen && !w.overlay->capture_keyboard && !w.window->cursor_override
        && w.overlay->draws.empty(), "not closed");
}

// `--editor`: the level first, the game from it.
void test_play()
{
    World w(true);
    ecs::Scene& scene = w.scenes();
    ecs::entity const crate = w.crate({ 0.0f, 0.0f, 0.0f });
    scene.add(w.reg, crate);
    w.window->cursor_mode = CursorMode::Locked; // the game's wish while playing
    // Nothing drawn yet when it opens.
    w.view->active = false;
    w.frame(3);
    CHECK(w.state->frozen && w.overlay->camera && w.overlay->capture_keyboard, "doesn't open on the level");
    w.click(w.pixel({ 0.0f, 0.0f, 5.0f }));
    w.pull({ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f });
    CHECK(w.transform(crate).get_local_position().z > 5.0f, "not edited");

    // The Play button, somewhere in the middle of the toolbar.
    for (float x = 500.0f; x < 640.0f && !w.state->start_level; x += 10.0f)
        w.click({ x, 37.0f });
    CHECK(w.state->start_level && !w.state->frozen && !w.overlay->camera && !w.overlay->capture_mouse
        && !w.overlay->capture_keyboard && !w.window->cursor_override, "Play doesn't play");
    CHECK(w.state->library_requests.empty(), "Play reloads the game");

    // The mouse back for a while, the game running on.
    w.key(input::KeyCode::LeftShift, true);
    w.frame();
    w.tap(input::KeyCode::F1);
    w.key(input::KeyCode::LeftShift, false);
    w.frame();
    CHECK(w.overlay->capture_mouse && !w.state->frozen && !w.overlay->camera
        && w.window->effective_cursor_mode() == CursorMode::Visible, "Shift F1 doesn't free the mouse");
    w.click({ 400.0f, 600.0f });
    CHECK(!w.overlay->capture_mouse && w.window->effective_cursor_mode() == CursorMode::Locked, "a click doesn't go back");

    w.tap(input::KeyCode::Pause);
    CHECK(w.state->frozen && w.overlay->capture_mouse && !w.overlay->camera, "not paused");
    w.tap(input::KeyCode::Pause);
    CHECK(!w.state->frozen && !w.overlay->capture_mouse, "not resumed");
    w.tap(input::KeyCode::F8);
    CHECK(!w.state->frozen && w.overlay->camera, "not ejected");
    w.tap(input::KeyCode::F8);
    CHECK(!w.state->frozen && !w.overlay->camera, "not back in the game");

    // Stop: the game reloaded, with what was edited.
    w.transform(crate).set_local_position({ 500.0f, 0.0f, 0.0f });
    w.tap(input::KeyCode::Escape);
    CHECK(w.state->frozen && w.overlay->camera && w.state->library_requests.size() == 1
        && w.state->library_requests[0].action == ecs::LibraryRequest::Action::ReloadGame, "not stopped");
    ecs::Scene next;
    next.path = scene.path;
    CHECK(next.resume(w.reg) && next.modified() && next.to_json() == scene.to_json(), "the edits are lost");
    w.state->library_requests.clear();

    // Esc is for stopping: nothing to stop.
    w.tap(input::KeyCode::Escape);
    CHECK(w.state->library_requests.empty() && w.overlay->camera, "Esc while editing");

    // Simulate, then the game quitting by itself: the editor stays.
    w.key(input::KeyCode::LeftAlt, true);
    w.frame();
    w.tap(input::KeyCode::S);
    w.key(input::KeyCode::LeftAlt, false);
    w.frame();
    CHECK(!w.state->frozen && w.overlay->camera, "not simulating");
    w.state->should_stop = true;
    w.frame();
    CHECK(!w.state->should_stop && w.state->library_requests.size() == 1, "Quit closes the editor");
}

void test_move()
{
    World w;
    ecs::Scene& scene = w.scenes();
    ecs::entity const crate = w.crate({ 0.0f, 0.0f, 0.0f });
    w.reg.emplace_component<physics::Collider3D>(crate);
    w.reg.emplace_component<physics::RigidBody3D>(crate).asleep = true;
    // What might have rested on it.
    ecs::entity const other = w.crate({ 90.0f, 0.0f, 0.0f });
    w.reg.emplace_component<physics::RigidBody3D>(other).asleep = true;
    scene.add(w.reg, crate);
    w.frame(2);
    w.tap(input::KeyCode::F1);

    // Not selected: nothing to hold.
    glm::vec2 const origin = w.pixel({ 0.0f, 0.0f, 0.0f });
    glm::vec2 const z_handle = origin - glm::vec2{ 0.0f, 45.0f };
    CHECK(near(w.transform(crate).get_local_position(), { 0.0f, 0.0f, 0.0f }), "moved by itself");

    w.click(w.pixel({ 0.0f, 0.0f, 5.0f }));
    w.drag(z_handle, { 0.0f, -60.0f });
    glm::vec3 const moved = w.transform(crate).get_local_position();
    CHECK(moved.z > 10.0f && std::abs(moved.x) < 0.01f && std::abs(moved.y) < 0.01f, "at %f %f %f", moved.x, moved.y, moved.z);
    CHECK(near(w.reg.get_components<ecs::GlobalTransform>()[crate]->get_position(), moved), "not shown where it is");
    CHECK(!w.reg.get_components<physics::RigidBody3D>()[crate]->asleep
        && !w.reg.get_components<physics::RigidBody3D>()[other]->asleep, "asleep in the air");

    auto const start = scene.start_transform(*w.reg.get_components<ecs::SceneObject>()[crate]);
    CHECK(start && near(start->get_local_position(), moved), "not kept in the scene");

    // A click next to it lets go of it.
    w.click({ 400.0f, 600.0f });
    w.drag(w.pixel(moved) - glm::vec2{ 0.0f, 45.0f }, { 0.0f, -60.0f });
    // (That drag began on nothing, or on the crate itself: a selection.)
    CHECK(near(w.transform(crate).get_local_position(), moved), "moved while not selected");
}

// A screen's elements: shown by themselves, selected, pulled.
void test_flat()
{
    World w;
    ecs::Scene& scene = w.scenes();
    auto const box = [&](ui::Box const& made, std::optional<ecs::entity> parent) {
        ecs::entity const e = w.place({ 0.0f, 0.0f, 0.0f }, parent);
        w.reg.emplace_component<ui::Box>(e, made);
        w.reg.emplace_component<components2d::Rect>(e);
        scene.add(w.reg, e);
        return e;
    };
    using Size = ui::Box::Size;
    ecs::entity const screen = box({ .width = Size::Percent, .height = Size::Percent }, std::nullopt);
    ecs::entity const panel = box({ .anchor = { 0.5f, 0.5f }, .pivot = { 0.5f, 0.5f }, .width = Size::Pixels, .height = Size::Pixels,
        .size = { 400.0f, 300.0f } }, screen);
    ecs::entity const button = box({ .offset = { 50.0f, 50.0f }, .width = Size::Pixels, .height = Size::Pixels,
        .size = { 200.0f, 100.0f } }, panel);
    ui::Interface interface;
    auto const frame = [&](int count = 2) {
        for (int i = 0; i < count; ++i) {
            interface.layout(w.reg, { kWidth, kHeight });
            w.frame();
        }
    };
    frame();
    w.tap(input::KeyCode::F1);
    frame();
    CHECK(!w.overlay->hide_2d && w.overlay->frame_2d, "a screen to edit, hidden");
    glm::vec4 const shown = w.overlay->frame_2d.value_or(glm::vec4(1.0f));
    CHECK(shown.z < kWidth && std::abs(shown.z / shown.w - kWidth / kHeight) < 0.01f, "not the whole screen, smaller");
    auto const on_screen = [&](ecs::entity e) {
        ui::Box const& at = *w.reg.get_components<ui::Box>()[e];
        return glm::vec2(shown) + (at.rect_position + at.rect_size * 0.5f) * (shown.z / kWidth);
    };
    auto const offset = [&](ecs::entity e) { return w.reg.get_components<ui::Box>()[e]->offset; };

    // The one in front; twice as far in the game's pixels if it's half as big.
    w.drag(on_screen(button), glm::vec2(60.0f, -30.0f) * (shown.z / kWidth));
    CHECK(glm::length(offset(button) - glm::vec2(110.0f, 20.0f)) < 1.5f && offset(panel) == glm::vec2(0.0f), "moved to %g, %g",
        static_cast<double>(offset(button).x), static_cast<double>(offset(button).y));
    CHECK(scene.modified(), "not recorded");
    frame();

    // Clicked again without moving: the one below, then pulled from there.
    glm::vec2 const at = on_screen(button);
    glm::vec2 const before = offset(button);
    w.click(at);
    CHECK(offset(button) == before && offset(panel) == glm::vec2(0.0f), "a click moved something");
    w.drag(at, { 20.0f, 0.0f });
    CHECK(offset(button) == before && offset(panel).x > 20.0f, "not the panel: %g, %g", static_cast<double>(offset(button).x),
        static_cast<double>(offset(panel).x));
    std::filesystem::remove_all("editor_tests_files");
}

// From one scene to another and back, the game played in between.
void test_scenes()
{
    World w(true);
    ecs::Scene& scene = w.scenes();
    ecs::entity const crate = w.crate({ 0.0f, 0.0f, 0.0f });
    scene.add(w.reg, crate);
    w.frame(3);
    w.click(w.pixel({ 0.0f, 0.0f, 5.0f }));

    // Open over again: other entities, the same object selected.
    auto& scenes = *w.reg.resource<scenes::Scenes>().operator->().operator->();
    auto const only_crate = [&] { return w.reg.entity_from_index(w.reg.get_components<components3d::Cuboid>().used_indices().at(0)); };
    w.place({ 900.0f, 0.0f, 0.0f });
    scenes.open("level");
    scenes.apply(w.reg);
    w.frame(3);
    w.pull({ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f });
    float const height = w.transform(only_crate()).get_local_position().z;
    CHECK(height > 5.0f, "not selected anymore");
    CHECK(scenes.modified(w.reg, "level"), "not in the scene");

    // Played, the game goes to another one: Stop comes back to this one.
    w.tap(input::KeyCode::F2);
    scenes.open("other");
    scenes.apply(w.reg);
    w.frame(2);
    CHECK(w.reg.get_components<components3d::Cuboid>().used_indices().empty(), "the crate came along");
    // One frame: Core reloads the game at its end.
    w.key(input::KeyCode::Escape, true);
    w.frame();
    CHECK(w.state->library_requests.size() == 1, "not stopped");
    w.state->library_requests.clear();
    w.reg.delete_all_entities();
    scenes.begin(w.reg, "other", "other");
    CHECK(scenes.current() == "level", "back to %s", scenes.current().c_str());
    CHECK(w.transform(only_crate()).get_local_position().z == height, "the edits are lost");
    w.frame(3);

    // Ctrl S.
    w.key(input::KeyCode::LeftControl, true);
    w.frame();
    w.tap(input::KeyCode::S);
    w.key(input::KeyCode::LeftControl, false);
    w.frame();
    CHECK(!scenes.modified(w.reg, "level"), "not saved");
    std::filesystem::remove_all("editor_tests_files");
}

void test_turn_and_scale()
{
    World w;
    ecs::entity const crate = w.crate({ 0.0f, 0.0f, 0.0f });
    w.frame(2);
    w.tap(input::KeyCode::F1);
    w.click(w.pixel({ 0.0f, 0.0f, 5.0f }));

    w.tap(input::KeyCode::R);
    w.drag(w.pixel({ 0.0f, 0.0f, 0.0f }) - glm::vec2{ 0.0f, 45.0f }, { 0.0f, -40.0f });
    glm::vec3 const scale = w.transform(crate).get_local_scale();
    CHECK(scale.z > 1.2f && std::abs(scale.x - 1.0f) < 0.001f && std::abs(scale.y - 1.0f) < 0.001f,
        "scaled %f %f %f", scale.x, scale.y, scale.z);

    // The ring around z, found by its nearest point: under the origin.
    w.tap(input::KeyCode::E);
    glm::vec2 const origin = w.pixel({ 0.0f, 0.0f, 0.0f });
    for (float down = 15.0f; down < 120.0f && w.transform(crate).get_local_rotation() == glm::quat(1.0f, 0.0f, 0.0f, 0.0f); down += 3.0f) {
        // A drag that misses is a click on nothing: selected again.
        w.click(w.pixel({ 0.0f, 0.0f, 5.0f }));
        w.drag(origin + glm::vec2{ 0.0f, down }, { 40.0f, 0.0f });
    }
    glm::quat const turned = w.transform(crate).get_local_rotation();
    CHECK(std::abs(turned.z) > 0.05f && std::abs(turned.x) < 0.001f && std::abs(turned.y) < 0.001f,
        "turned %f %f %f %f", turned.w, turned.x, turned.y, turned.z);
    CHECK(near(w.transform(crate).get_local_scale(), scale), "turning changed the scale");
    CHECK(near(w.transform(crate).get_local_position(), { 0.0f, 0.0f, 0.0f }), "turning moved it");
}

// The handles turn with what they hold.
void test_own_axes()
{
    World w;
    ecs::entity const crate = w.crate({ 0.0f, 0.0f, 0.0f });
    glm::quat const turned = glm::angleAxis(glm::radians(30.0f), glm::vec3{ 0.0f, 0.0f, 1.0f });
    w.transform(crate).set_local_rotation(turned);
    w.frame(2);
    w.tap(input::KeyCode::F1);
    w.click(w.pixel({ 0.0f, 0.0f, 5.0f }));

    glm::vec3 const axis = turned * glm::vec3{ 1.0f, 0.0f, 0.0f };
    w.pull({ 0.0f, 0.0f, 0.0f }, axis);
    glm::vec3 const moved = w.transform(crate).get_local_position();
    CHECK(glm::dot(moved, axis) > 5.0f && near(moved, axis * glm::dot(moved, axis)), "at %f %f %f", moved.x, moved.y, moved.z);

    w.tap(input::KeyCode::R);
    w.pull(moved, axis);
    glm::vec3 const scale = w.transform(crate).get_local_scale();
    CHECK(scale.x > 1.2f && std::abs(scale.y - 1.0f) < 0.001f && std::abs(scale.z - 1.0f) < 0.001f,
        "scaled %f %f %f", scale.x, scale.y, scale.z);
    CHECK(std::abs(glm::dot(w.transform(crate).get_local_rotation(), turned)) > 0.99999f, "scaling turned it");
}

void test_child()
{
    World w;
    ecs::entity const parent = w.place({ 30.0f, 0.0f, 0.0f });
    // On its side: the world's z is not the child's.
    w.transform(parent).set_local_rotation(glm::angleAxis(glm::radians(90.0f), glm::vec3{ 1.0f, 0.0f, 0.0f }));
    ecs::entity const child = w.crate({ 0.0f, 0.0f, 0.0f }, parent);
    w.frame(3);
    w.tap(input::KeyCode::F1);
    glm::vec3 const before = w.reg.get_components<ecs::GlobalTransform>()[child]->get_position();
    auto const inside = glm::vec3(w.reg.get_components<ecs::GlobalTransform>()[child]->matrix * glm::vec4(0.0f, 0.0f, 15.0f, 1.0f));
    // Away from the parent's own icon.
    w.click(w.pixel(inside));
    glm::vec3 const axis{ 0.0f, -1.0f, 0.0f }; // its z, in the world
    w.pull(before, axis);
    glm::vec3 const moved = w.reg.get_components<ecs::GlobalTransform>()[child]->get_position() - before;
    CHECK(glm::dot(moved, axis) > 5.0f && near(moved, axis * glm::dot(moved, axis)), "by %f %f %f", moved.x, moved.y, moved.z);
    CHECK(near(w.transform(parent).get_local_position(), { 30.0f, 0.0f, 0.0f }), "the parent moved");
}

// In the Outliner: onto another row, then below them all.
void test_attach()
{
    World w;
    ecs::Scene& scene = w.scenes();
    ecs::entity const parent = w.crate({ 30.0f, 10.0f, 5.0f });
    w.transform(parent).set_local_rotation(glm::angleAxis(glm::radians(90.0f), glm::vec3{ 0.0f, 0.0f, 1.0f }));
    w.transform(parent).set_local_scale({ 2.0f, 2.0f, 2.0f });
    ecs::entity const child = w.crate({ -40.0f, 0.0f, 0.0f });
    ecs::entity const outside = w.crate({ 0.0f, 90.0f, 0.0f });
    scene.add(w.reg, parent);
    scene.add(w.reg, child);
    w.frame(2);
    w.tap(input::KeyCode::F1);

    auto& globals = w.reg.get_components<ecs::GlobalTransform>();
    glm::mat4 const before = globals[child]->matrix;
    auto const row = [](int i) { return glm::vec2{ 1050.0f, 112.0f + 17.0f * static_cast<float>(i) }; };
    auto const same_place = [&] {
        for (int i = 0; i < 4; ++i)
            if (glm::length(globals[child]->matrix[i] - before[i]) > 0.001f)
                return false;
        return true;
    };

    w.drag(row(1), row(0) - row(1));
    CHECK(globals[child]->_parent == parent, "not attached");
    CHECK(same_place(), "attaching moved it");
    CHECK(scene.to_json().find("\"parent\": 1") != std::string::npos, "not in the scene");
    auto const start = scene.start_transform(*w.reg.get_components<ecs::SceneObject>()[child]);
    CHECK(start && *start == w.transform(child), "the scene has its old place");

    // Under its own child, or under what isn't saved: no.
    w.drag(row(0), row(1) - row(0));
    CHECK(!globals[parent]->_parent && globals[child]->_parent == parent, "a loop of parents");
    w.drag(row(1), row(2) - row(1));
    CHECK(globals[child]->_parent == parent, "attached to #%zu, out of the scene", static_cast<std::size_t>(outside));

    w.drag(row(1), { 0.0f, 120.0f });
    CHECK(!globals[child]->_parent, "not detached");
    CHECK(same_place(), "detaching moved it");
    CHECK(scene.to_json().find("\"parent\"") == std::string::npos, "still attached in the scene");
}

struct Chaser {
    std::optional<ecs::entity> prey;
    std::optional<ecs::entity> leader;
};

// Any field pointing to an entity: in circles only where it's allowed.
void test_select_entity()
{
    World w;
    w.reg.describe_component<Chaser>()
        .select_entity("prey", &Chaser::prey).allow_recursion()
        .select_entity("leader", &Chaser::leader);
    ecs::entity const a = w.reg.create_entity(Chaser{});
    ecs::entity const b = w.reg.create_entity(Chaser{});
    ecs::entity const c = w.reg.create_entity(Chaser{});
    auto& chasers = w.reg.get_components<Chaser>();
    auto const& info = *w.reg.component_infos().back();
    auto const& prey = info.fields[0];
    auto const& leader = info.fields[1];

    CHECK(editor::point_to(w.reg, a, info, prey, b) && editor::point_to(w.reg, b, info, prey, a)
        && chasers[a]->prey == b && chasers[b]->prey == a, "two entities can't point to each other");
    CHECK(editor::point_to(w.reg, c, info, prey, c), "nor one to itself");

    CHECK(editor::point_to(w.reg, a, info, leader, b) && editor::point_to(w.reg, b, info, leader, c), "a chain refused");
    CHECK(!editor::point_to(w.reg, c, info, leader, a) && !chasers[c]->leader, "a loop of three");
    CHECK(!editor::point_to(w.reg, b, info, leader, a) && chasers[b]->leader == c, "a loop of two");
    CHECK(!editor::point_to(w.reg, a, info, leader, a), "pointing to itself");
    CHECK(editor::point_to(w.reg, a, info, leader, std::nullopt) && !chasers[a]->leader, "can't let go");
}

void test_invisible()
{
    World w;
    ecs::entity const lamp = w.place({ 40.0f, 0.0f, 20.0f });
    auto& light = w.reg.emplace_component<components3d::Light>(lamp);
    light.type = components3d::Light::Type::Point;
    light.range = 30.0f;
    w.frame(2);
    w.tap(input::KeyCode::F1);

    // Its icon selects it, like anything else.
    w.click(w.pixel({ 40.0f, 0.0f, 20.0f }));
    w.drag(w.pixel({ 40.0f, 0.0f, 20.0f }) - glm::vec2{ 0.0f, 45.0f }, { 0.0f, -60.0f });
    glm::vec3 const moved = w.transform(lamp).get_local_position();
    CHECK(moved.z > 30.0f && std::abs(moved.x - 40.0f) < 0.01f, "at %f %f %f", moved.x, moved.y, moved.z);

    w.tap(input::KeyCode::F);
    glm::vec2 const at = w.pixel(moved);
    CHECK(glm::length(at - glm::vec2{ kWidth, kHeight } * 0.5f) < 1.0f, "F put it at %f %f", at.x, at.y);
}

}

int main()
{
    std::printf("modes\n");
    test_modes();
    std::printf("play\n");
    test_play();
    std::printf("move\n");
    test_move();
    test_flat();
    test_scenes();
    std::printf("turn and scale\n");
    test_turn_and_scale();
    std::printf("own axes\n");
    test_own_axes();
    std::printf("child\n");
    test_child();
    std::printf("attach\n");
    test_attach();
    std::printf("select entity\n");
    test_select_entity();
    std::printf("invisible\n");
    test_invisible();
    std::printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

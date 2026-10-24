#include "Core.hpp"
#include "components/AudioSource.hpp"
#include "components/MusicSource.hpp"
#include "graphics/AssetStore.hpp"
#include "components/components2d.hpp"
#include "graphics/components3d.hpp"
#include "systems/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "systems/CollisionSystem.hpp"
#include "systems/GravitySystem.hpp"
#include "systems/MovementSystem.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include "systems/PlayerInputSystem.hpp"
#include "systems/SkeletalAnimationSystem.hpp"
#include "systems/SpriteAnimationSystem.hpp"
#include "systems/TransformSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Event.hpp"
#include "ecs/Registry.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/Environment.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include "input/InputBindings.hpp"
#include "input/PlayerInput.hpp"
#include "components/Collider2D.hpp"
#include "physics/CollisionEvent.hpp"
#include "components/Velocity.hpp"
#include "components/RigidBody.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "physics/Contact3DEvent.hpp"
#include "physics/PhysicsWorld3D.hpp"
#include "spatialgrid/SpatialGrid.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <memory>
#include <chrono>
#include <csignal>
#include <thread>
#include <utility>

using Clock = std::chrono::steady_clock;

namespace {

// Ctrl+C in headless mode: stop after the current frame, so Shutdown
// systems still run. A second Ctrl+C kills as usual.
volatile std::sig_atomic_t g_interrupted = 0;

extern "C" void on_interrupt(int)
{
    g_interrupted = 1;
    std::signal(SIGINT, SIG_DFL);
}

// A frame never runs more ticks than this. Past it (a long stall, the
// first frame after loading assets) the simulation slows down instead of
// trying to catch up, which would make the next frame even longer.
constexpr int kMaxTicksPerFrame = 5;

// What game and renderer plugins are built as on this platform.
#ifdef _WIN32
constexpr char const *kLibraryExtension = ".dll";
#else
constexpr char const *kLibraryExtension = ".so";
#endif

}

Core::Core(bool headless, std::string renderer, std::string game)
    : _requested_renderer(std::move(renderer))
    , _requested_game(std::move(game))
    , _headless(headless)
{
    _available_library = scan_for_libraries("./games");
    if (!_headless)
        _available_renderers = scan_for_libraries("./renderers");

    if (_available_library.empty()) {
        printf("No game found in ./games\n");
    } else {
        for (auto &str : _available_library) {
            printf("Game found: %s\n", str.c_str());
        }
    }

    if (_headless) {
        printf("Headless: no renderer\n");
    } else if (_available_renderers.empty()) {
        printf("No renderer found in ./renderers\n");
    } else {
        for (auto &str : _available_renderers) {
            printf("Renderer found: %s\n", str.c_str());
        }
    }
}

std::vector<std::string> Core::scan_for_libraries(std::string const& dir)
{
    std::vector<std::string> found;
    SafeDirectoryLister list;

    try {
        list.open(dir, false);
        while (list.isGood()) {
            std::string entry = list.get();
            if (entry.ends_with(kLibraryExtension))
                found.push_back(entry);
        }
    } catch (IDirectoryLister::OpenFailureException const&) {
    }

    return found;
}

std::string Core::select_library(std::vector<std::string> const& options, std::string const& kind,
    std::string const& requested)
{
    if (options.empty())
        return "";

    if (!requested.empty()) {
        for (auto const& option : options) {
            if (option == requested || option == requested + kLibraryExtension
                || option == "lib" + requested + kLibraryExtension)
                return option;
        }
        fprintf(stderr, "No %s named '%s', ignoring it.\n", kind.c_str(), requested.c_str());
    }

    if (options.size() == 1)
        return options.front();

    printf("Available %s:\n", kind.c_str());
    for (size_t i = 0; i < options.size(); ++i) {
        printf("  %zu: %s\n", i + 1, options[i].c_str());
    }

    std::size_t choice = 0;
    do {
        printf("Select a %s [1-%zu]: ", kind.c_str(), options.size());
        fflush(stdout);
        if (!(std::cin >> choice)) {
            // No console (stdin closed or empty): asking again would loop
            // forever.
            if (std::cin.eof()) {
                printf("\nNo input on stdin, using %s %s (--%s=<name> to choose)\n",
                    kind.c_str(), options.front().c_str(), kind.c_str());
                return options.front();
            }
            std::cin.clear();
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            choice = 0;
        }
    } while (choice < 1 || choice > options.size());

    return options[choice - 1];
}

void Core::register_native_components()
{
    _reg.register_component<ecs::GlobalTransform>();
    _reg.register_component<ecs::Transform>();
    _reg.register_component<components2d::Sprite>();
    _reg.register_component<components2d::SpriteFrame>();
    _reg.register_component<components2d::SpriteAnimation>();
    _reg.register_component<components2d::Text>();
    _reg.register_component<components2d::Visibility>();
    _reg.register_component<components2d::Circle>();
    _reg.register_component<components2d::Rect>();
    _reg.register_component<components2d::Camera2D>();
    _reg.register_component<components3d::Cuboid>();
    _reg.register_component<components3d::Sphere3D>();
    _reg.register_component<components3d::Camera>();
    _reg.register_component<components3d::MeshRenderer>();
    _reg.register_component<components3d::SkeletalAnimation>();
    _reg.register_component<components3d::Light>();
    _reg.register_component<components3d::Plane>();
    _reg.register_component<components3d::Material>();
    _reg.register_component<audio::AudioSource>();
    _reg.register_component<audio::MusicSource>();
    _reg.register_component<physics::Collider2D>();
    _reg.register_component<physics::Velocity>();
    _reg.register_component<physics::RigidBody>();
    _reg.register_component<physics::Airborne>();
    _reg.register_component<physics::Collider3D>();
    _reg.register_component<physics::RigidBody3D>();
    _reg.register_component<input::PlayerInput>();
    _reg.register_component<input::InputBindings>();
}

void Core::register_native_resources()
{
    _reg.emplace_resource<renderer::WindowInfo>(1280, 720, "Engine");
    _reg.emplace_resource<renderer::Environment>();
    _reg.emplace_resource<ecs::EngineState>().headless = _headless;
    _reg.emplace_resource<input::ButtonInput<input::KeyCode>>();
    _reg.emplace_resource<input::ButtonInput<input::MouseButton>>();
    _reg.emplace_resource<assets::AssetStore>();
    // Shared broad-phase spatial index: MovementSystem rebuilds it every
    // frame, CollisionSystem (and anything else that declares it) can read
    // the same one instead of computing its own. See
    // spatialgrid/SpatialGrid.hpp.
    _reg.emplace_resource<physics::SpatialGrid>();
    _reg.emplace_resource<physics::CollisionStats>();
    // The 3D physics world (settings, stats, raycast/overlap queries),
    // stepped by PhysicsSystem3D.
    _reg.emplace_resource<physics::PhysicsWorld3D>();
}

void Core::register_native_events()
{
    // Raw input arrives once per frame and is read by per-frame systems
    // (Game systems read PlayerInput or ButtonInput instead).
    _reg.register_event<input::KeyEvent>(ecs::EventScope::Frame);
    _reg.register_event<input::CursorMovedEvent>(ecs::EventScope::Frame);
    _reg.register_event<input::MouseButtonEvent>(ecs::EventScope::Frame);
    _reg.register_event<physics::CollisionEvent>();
    _reg.register_event<physics::LandedEvent>();
    _reg.register_event<physics::Contact3DEvent>();
}

void Core::register_native_systems()
{
    if (_renderer) {
        _reg.systems().add_system(_renderer->get_init_window_system());
        _reg.systems().add_system(_renderer->get_close_window_system());
        // Registered after init-window so it's already run by the first
        // Graphics phase (Startup systems run in registration order, then
        // Graphics systems run every frame in that same registration order).
        _reg.systems().add_system(_renderer->get_load_assets_system());
        _reg.systems().add_system(_renderer->get_render_system());
        _reg.systems().add_system(_renderer->get_input_system());
        _reg.systems().add_system(_renderer->get_audio_system());
    }
    // Input systems run in registration order: after the renderer's, which
    // fills ButtonInput and the cursor events this one reads.
    _reg.systems().add_system(std::make_unique<PlayerInputSystem>());

    auto movement_id = _reg.systems().add_system(std::make_unique<MovementSystem>());
    auto transform_id = _reg.systems().add_system(std::make_unique<TransformSystem>());
    // Explicit dependency, same reasoning as collision_id below:
    // component-conflict layering alone doesn't guarantee TransformSystem
    // runs after MovementSystem within the same layer-selection pass, and
    // it needs this frame's up-to-date Transform (moved by velocity), not
    // last frame's.
    transform_id.depends_on(movement_id);

    // Explicit dependency: component-conflict layering alone doesn't
    // guarantee CollisionSystem runs after TransformSystem within the
    // same layer-selection pass, and it needs this frame's up-to-date
    // GlobalTransform, not last frame's.
    auto collision_id = _reg.systems().add_system(std::make_unique<CollisionSystem>());
    collision_id.depends_on(transform_id);

    // Before TransformSystem, same reason as MovementSystem: it changes
    // Transform (altitude), and this frame's GlobalTransform should
    // reflect it.
    auto gravity_id = _reg.systems().add_system(std::make_unique<GravitySystem>());
    transform_id.depends_on(gravity_id);

    // Same as gravity (moves Transform, so before TransformSystem), and
    // after GravitySystem: that one replace()s this frame's LandedEvent
    // queue, this one appends to it.
    auto physics3d_id = _reg.systems().add_system(std::make_unique<PhysicsSystem3D>());
    physics3d_id.depends_on(gravity_id);
    transform_id.depends_on(physics3d_id);

    // No explicit ordering needed relative to rendering: this is Game
    // category, RaylibRenderSystem is Graphics, and Graphics only starts
    // once every Game system has finished for the frame.
    _reg.systems().add_system(std::make_unique<SpriteAnimationSystem>());
    _reg.systems().add_system(std::make_unique<SkeletalAnimationSystem>());
}

void Core::load_renderer()
{
    std::string chosen = select_library(_available_renderers, "renderer", _requested_renderer);

    if (chosen.empty()) {
        fprintf(stderr, "Fatal: no renderer found in ./renderers, cannot continue.\n");
        std::exit(1);
    }

    try {
        _renderer_loader.open("./renderers/" + chosen);
        _renderer = _renderer_loader.getSym("starter");
        printf("Loaded renderer: %s\n", chosen.c_str());
    } catch (DLLdr::DLLoaderException const& e) {
        fprintf(stderr, "Fatal: failed to load renderer '%s': %s\n", chosen.c_str(), e.what());
        std::exit(1);
    }
}

void Core::load_game()
{
    std::string chosen = select_library(_available_library, "game", _requested_game);

    if (chosen.empty())
        return;

    try {
        _game_loader.open("./games/" + chosen);
        _game = _game_loader.getSym("starter");
        printf("Loaded game: %s\n", _game->name.c_str());
        _game->on_init(_reg);
    } catch (DLLdr::DLLoaderException const& e) {
        printf("Failed to load game '%s': %s\n", chosen.c_str(), e.what());
    }
}

void Core::end_tick(bool first_of_frame)
{
    for (auto &input : _reg.get_components<input::PlayerInput>())
        if (input)
            input->previous_buttons = input->buttons;

    if (!first_of_frame)
        return;
    if (auto keys = _reg.resource<input::ButtonInput<input::KeyCode>>(); keys.is_valid())
        keys->clear();
    if (auto buttons = _reg.resource<input::ButtonInput<input::MouseButton>>(); buttons.is_valid())
        buttons->clear();
}

void Core::run()
{
    if (_headless)
        std::signal(SIGINT, on_interrupt);
    else
        load_renderer();
    register_native_components();
    register_native_resources();
    register_native_events();
    register_native_systems();
    load_game();

    GameTime time;
    // Real time not simulated yet, in seconds.
    float accumulator = 0.0f;

    _reg.systems().build_dependencies();
    _reg.run_startup_systems();

    while (!_reg.resource<ecs::EngineState>()->should_stop) {
        time.tick();
        float const dt = time.delta_time();
        float time_scale = 1.0f;
        float fixed_dt = 0.0f;
        {
            auto state = _reg.resource<ecs::EngineState>();
            if (g_interrupted)
                state->should_stop = true;
            state->unscaled_delta_time = dt;
            time_scale = state->time_scale;
            fixed_dt = state->fixed_delta_time;
        }

        // How many ticks real time calls for. Ticks run even while the
        // game is paused (time_scale 0, so dt 0): menus are Game systems
        // too, and need to see their keys.
        int ticks = 1;
        if (fixed_dt > 0.0f) {
            accumulator += dt;
            ticks = static_cast<int>(accumulator / fixed_dt);
            if (ticks > kMaxTicksPerFrame) {
                ticks = kMaxTicksPerFrame;
                accumulator = 0.0f;
            } else {
                accumulator -= static_cast<float>(ticks) * fixed_dt;
            }
        }

        _reg.run_input_systems(dt * time_scale);
        for (int i = 0; i < ticks; ++i) {
            float tick_dt = dt;
            {
                auto state = _reg.resource<ecs::EngineState>();
                ++state->tick;
                // Re-read every tick: a tick may pause or resume the game.
                time_scale = state->time_scale;
                if (fixed_dt > 0.0f)
                    tick_dt = fixed_dt;
            }
            _reg.run_tick(tick_dt * time_scale);
            end_tick(i == 0);
        }
        {
            auto state = _reg.resource<ecs::EngineState>();
            state->tick_alpha = fixed_dt > 0.0f ? accumulator / fixed_dt : 0.0f;
            time_scale = state->time_scale;
        }
        _reg.run_update_systems(dt * time_scale);
        _reg.run_graphics_systems(dt * time_scale);

        // Nothing to draw, so nothing to do until the next tick is due
        // (a window would wait on vsync instead).
        if (_headless && fixed_dt > 0.0f && fixed_dt > accumulator)
            std::this_thread::sleep_for(std::chrono::duration<float>(fixed_dt - accumulator));
    }
    _reg.run_shutdown_systems();
}

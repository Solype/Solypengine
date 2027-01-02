#include "Core.hpp"
#include "audio/SoundQueue.hpp"
#include "components/AudioSource.hpp"
#include "components/MusicSource.hpp"
#include "components/Name.hpp"
#include "components/TickBehavior.hpp"
#include "components/NativeDescriptions.hpp"
#include "graphics/AssetStore.hpp"
#include "components/components2d.hpp"
#include "graphics/components3d.hpp"
#include "systems/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "systems/PlayerInputSystem.hpp"
#include "systems/SkeletalAnimationSystem.hpp"
#include "systems/ParticleSystem.hpp"
#include "systems/SpriteAnimationSystem.hpp"
#include "systems/TickBehaviorSystem.hpp"
#include "systems/PoseSystem.hpp"
#include "systems/TransformSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Event.hpp"
#include "ecs/Registry.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "graphics/CameraView.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/Environment.hpp"
#include "graphics/LightGrid.hpp"
#include "graphics/UiOverlay.hpp"
#include "graphics/TextMetrics.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include "input/InputBindings.hpp"
#include "input/PlayerInput.hpp"
#include "scene/Scene.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <chrono>
#include <csignal>
#include <future>
#include <thread>
#include <utility>

#ifdef _WIN32
// Declared here: <windows.h> would bring its macros into the whole file.
extern "C" __declspec(dllimport) unsigned int __stdcall timeBeginPeriod(unsigned int);
#endif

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

// A plugin's name, from its file: libstats.so -> stats (its CMake target).
std::string plugin_name(std::string file)
{
    file.resize(file.size() - std::strlen(kLibraryExtension));
    if (file.starts_with("lib"))
        file.erase(0, 3);
    return file;
}

// Who registered what (registry::begin_owner), for unloading.
std::string plugin_owner(std::string const& name)
{
    return "plugin:" + name;
}

constexpr char const *kGameOwner = "game";

// What the library declares with ecs/Declare.hpp's macros.
template<typename Library>
ecs::Declarations declared_by(DLLdr::DLLoader<Library> const& loader)
{
    auto const find = reinterpret_cast<ecs::Declarations const *(*)()>(loader.find("solypengine_declarations"));
    return find ? *find() : ecs::Declarations {};
}

// on_init, and what's declared.
template<typename Library>
void initialize(ecs::registry& reg, std::string const& owner, Library& library, ecs::Declarations const& declared)
{
    reg.begin_owner(owner);
    declared.register_components(reg);
    library.on_init(reg);
    declared.add_systems(reg);
    reg.end_owner();
}

bool contains(std::vector<std::string> const& names, std::string const& name)
{
    return std::find(names.begin(), names.end(), name) != names.end();
}

}

Core::Core(bool headless, std::string renderer, std::string game, std::vector<std::string> arguments)
    : _requested_renderer(std::move(renderer))
    , _requested_game(std::move(game))
    , _headless(headless)
    , _arguments(std::move(arguments))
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
    // A packaged game has everything in it, whatever is around it.
    if (DLLdr::has_builtin())
        return DLLdr::builtin_in(dir);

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
    _reg.register_component<components2d::Layer>();
    _reg.register_component<components2d::Circle>();
    _reg.register_component<components2d::RectStyle>();
    _reg.register_component<components2d::Opacity>();
    _reg.register_component<components2d::Clip>();
    _reg.register_component<components2d::Rect>();
    _reg.register_component<components2d::Camera2D>();
    _reg.register_component<components2d::WorldAnchor>();
    _reg.register_component<components2d::CanvasTarget>();
    _reg.register_component<components3d::Cuboid>();
    _reg.register_component<components3d::CuboidChunk>();
    _reg.register_component<components3d::Relief>();
    _reg.register_component<ecs::DrawnRotation>();
    _reg.register_component<components3d::Sphere3D>();
    _reg.register_component<components3d::Camera>();
    _reg.register_component<components3d::MeshRenderer>();
    _reg.register_component<components3d::SkeletalAnimation>();
    _reg.register_component<components3d::Pose>();
    _reg.register_component<components3d::AnimationLayers>();
    _reg.register_component<components3d::BoneRotations>();
    _reg.register_component<components3d::AttachToBone>();
    _reg.register_component<components3d::Light>();
    _reg.register_component<components3d::Plane>();
    _reg.register_component<components3d::Material>();
    _reg.register_component<components3d::Billboard>();
    _reg.register_component<components3d::Particles>();
    _reg.register_component<components3d::NotOccluding>();
    _reg.register_component<components3d::MaterialColors>();
    _reg.register_component<components3d::Highlight>();
    _reg.register_component<components3d::Text3D>();
    _reg.register_component<audio::AudioSource>();
    _reg.register_component<audio::AudioListener>();
    _reg.register_component<audio::MusicSource>();
    _reg.register_component<input::PlayerInput>();
    _reg.register_component<input::InputBindings>();
    _reg.register_component<ecs::Name>();
    _reg.register_component<ecs::TickBehavior>();
    _reg.register_component<ecs::SceneObject>();
    describe_native_components(_reg);
}

void Core::register_native_resources()
{
    _reg.emplace_resource<renderer::WindowInfo>(1280, 720, "Engine");
    _reg.emplace_resource<renderer::Environment>();
    _reg.emplace_resource<renderer::LightGrid>();
    _reg.emplace_resource<renderer::CameraView>();
    _reg.emplace_resource<renderer::TextMetrics>();
    _reg.emplace_resource<renderer::SceneOccluders>();
#ifdef SOLYPENGINE_EDITOR_TOOLS
    _reg.emplace_resource<renderer::UiOverlay>();
    _reg.emplace_resource<ecs::SceneDraft>();
#endif
    auto &state = _reg.emplace_resource<ecs::EngineState>();
    state.headless = _headless;
    state.arguments = _arguments;
    _reg.emplace_resource<input::ButtonInput<input::KeyCode>>();
    _reg.emplace_resource<input::ButtonInput<input::MouseButton>>();
    _reg.emplace_resource<assets::AssetStore>();
    _reg.emplace_resource<anim::Models>();
    _reg.emplace_resource<audio::SoundQueue>();
}

void Core::register_native_events()
{
    // Raw input arrives once per frame and is read by per-frame systems
    // (Game systems read PlayerInput or ButtonInput instead).
    _reg.register_event<input::KeyEvent>(ecs::EventScope::Frame);
    _reg.register_event<input::CursorMovedEvent>(ecs::EventScope::Frame);
    _reg.register_event<input::MouseButtonEvent>(ecs::EventScope::Frame);
    _reg.register_event<input::TextEvent>(ecs::EventScope::Frame);
    _reg.register_event<input::MouseWheelEvent>(ecs::EventScope::Frame);
    _reg.register_event<input::GamepadButtonEvent>(ecs::EventScope::Frame);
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

    _reg.systems().add_system(std::make_unique<TickBehaviorSystem>(_reg));

    // The physics plugin (plugins/physics) orders its systems around this
    // one: what moves Transform before it, what reads GlobalTransform after.
    auto const clocks = _reg.systems().add_system(std::make_unique<SkeletalAnimationSystem>());
    auto poses = _reg.systems().add_system(std::make_unique<PoseSystem>());
    poses.depends_on(clocks);
    _reg.systems().add_system(std::make_unique<TransformSystem>()).depends_on(poses);

    // No explicit ordering needed relative to rendering: this is Game
    // category, RaylibRenderSystem is Graphics, and Graphics only starts
    // once every Game system has finished for the frame.
    _reg.systems().add_system(std::make_unique<SpriteAnimationSystem>());
    _reg.systems().add_system(std::make_unique<ParticleSystem>());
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

void Core::load_plugins()
{
    // Before opening any plugin or game: they may link against plugins.
    DLLdr::add_search_directory("./plugins");

    for (auto const& file : scan_for_libraries("./plugins"))
        load_plugin(plugin_name(file));
}

bool Core::load_plugin(std::string const& name)
{
    if (contains(_plugin_names, name))
        return true;
    if (contains(_plugins_loading, name)) {
        fprintf(stderr, "Plugin '%s' is part of a dependency cycle\n", name.c_str());
        return false;
    }

    auto const files = scan_for_libraries("./plugins");
    auto const file = std::find_if(files.begin(), files.end(),
        [&](std::string const& f) { return plugin_name(f) == name; });
    if (file == files.end()) {
        fprintf(stderr, "Plugin '%s' isn't in ./plugins\n", name.c_str());
        return false;
    }

    // `loader` before `plugin`: on failure, the object is destroyed before
    // its code is unmapped.
    auto loader = std::make_unique<DLLdr::DLLoader<PluginInterface>>();
    std::unique_ptr<PluginInterface> plugin;
    try {
        loader->open("./plugins/" + *file);
        plugin = loader->getSym("starter");
    } catch (DLLdr::DLLoaderException const& e) {
        fprintf(stderr, "Plugin '%s' not loaded: %s\n", file->c_str(), e.what());
        return false;
    }

    // Depth first: its dependencies are initialized right before it.
    _plugins_loading.push_back(name);
    for (auto const& dependency : plugin->dependencies) {
        if (!load_plugin(dependency)) {
            fprintf(stderr, "Plugin '%s' not initialized: its dependency '%s' wasn't\n", name.c_str(),
                dependency.c_str());
            std::erase(_plugins_loading, name);
            return false;
        }
    }
    std::erase(_plugins_loading, name);

    initialize(_reg, plugin_owner(name), *plugin, declared_by(*loader));
    printf("Loaded plugin: %s\n", name.c_str());
    _plugin_names.push_back(name);
    _plugins.push_back(std::move(plugin));
    _plugin_loaders.push_back(std::move(loader));
    _owners_loaded.push_back(plugin_owner(name));
    return true;
}

void Core::load_game()
{
    std::string chosen = select_library(_available_library, "game", _requested_game);

    if (!chosen.empty())
        open_game(chosen);
}

bool Core::open_game(std::string const& file)
{
    _game_file = file;
    try {
        _game_loader.open("./games/" + file);
        _game = _game_loader.getSym("starter");
    } catch (DLLdr::DLLoaderException const& e) {
        printf("Failed to load game '%s': %s\n", file.c_str(), e.what());
        return false;
    }
    for (auto const& required : _game->plugins) {
        if (!load_plugin(required)) {
            printf("Failed to load game '%s': plugin '%s' isn't loaded\n", file.c_str(), required.c_str());
            _game.reset();
            _game_loader.close();
            return false;
        }
    }
    printf("Loaded game: %s\n", _game->name.c_str());
    ecs::Declarations declared = declared_by(_game_loader);
#ifdef SOLYPENGINE_EDITOR_TOOLS
    // Its systems may each be a library of their own.
    if (auto const headers = reinterpret_cast<char const *(*)()>(_game_loader.find("solypengine_shared_headers"))) {
        _systems.open("./games/" + plugin_name(file) + ".systems", headers(), std::move(declared));
        declared = _systems.declarations();
    }
#endif
    initialize(_reg, kGameOwner, *_game, declared);
    _owners_loaded.push_back(kGameOwner);
    return true;
}

bool Core::reload_game()
{
    if (_game_file.empty())
        return false;
    unload_game();
    return open_game(_game_file);
}

bool Core::reload_plugin(std::string const& name, GameUnload game)
{
    if (!contains(_plugin_names, name))
        return load_plugin(name);

    // What unloading it takes along, to bring it back after: the plugins
    // depending on it, directly or not (in load order, which puts
    // dependencies first), and the game.
    std::vector<std::string> dependents;
    for (std::size_t i = 0; i < _plugins.size(); ++i) {
        for (auto const& dependency : _plugins[i]->dependencies) {
            if (dependency == name || contains(dependents, dependency)) {
                dependents.push_back(_plugin_names[i]);
                break;
            }
        }
    }
    bool const game_listed = _game && contains(_game->plugins, name);

    unload_plugin(name, game);
    bool const loaded = load_plugin(name);
    for (auto const& dependent : dependents)
        load_plugin(dependent);
    if (game_listed && game == GameUnload::Unload)
        reload_game();
    else if (game_listed && loaded && _game)
        _game->plugins.push_back(name); // Keep took it off
    return loaded;
}

void Core::unload_game()
{
    if (!_game)
        return;

    // Entities first: their components' destructors may be the game's.
    _reg.delete_all_entities();
    _reg.unload_owner(kGameOwner);
    printf("Unloaded game: %s\n", _game->name.c_str());
    _game.reset();
#ifdef SOLYPENGINE_EDITOR_TOOLS
    _systems.close();
#endif
    _game_loader.close();
}

bool Core::unload_plugin(std::string name, GameUnload game)
{
    if (!contains(_plugin_names, name))
        return false;

    if (_game && contains(_game->plugins, name)) {
        if (game == GameUnload::Unload) {
            unload_game();
        } else {
            printf("Game %s keeps running without plugin %s: its systems using %s's components are removed\n",
                _game->name.c_str(), name.c_str(), name.c_str());
            // It doesn't need it anymore.
            std::erase(_game->plugins, name);
        }
    }
    // Its dependents first: they may read what it registered.
    for (;;) {
        auto dependent = std::find_if(_plugins.begin(), _plugins.end(),
            [&](auto const& plugin) { return contains(plugin->dependencies, name); });
        if (dependent == _plugins.end())
            break;
        unload_plugin(_plugin_names[static_cast<std::size_t>(dependent - _plugins.begin())], game);
    }

    auto const index = std::find(_plugin_names.begin(), _plugin_names.end(), name) - _plugin_names.begin();
    _reg.unload_owner(plugin_owner(name));
    // The object, then its code (a library other plugins link against
    // stays mapped until they're closed too).
    _plugins.erase(_plugins.begin() + index);
    _plugin_loaders.erase(_plugin_loaders.begin() + index);
    _plugin_names.erase(_plugin_names.begin() + index);
    printf("Unloaded plugin: %s\n", name.c_str());
    return true;
}

void Core::run_long(std::function<void()> const& work)
{
    if (_headless || !_renderer || !_reg.resource<ecs::EngineState>()->loading_screen) {
        work();
        return;
    }
    auto done = std::async(std::launch::async, work);
    // Not for what nobody has the time to see.
    auto wait = std::chrono::milliseconds(150);
    while (done.wait_for(wait) != std::future_status::ready) {
        _renderer->draw_loading();
        wait = std::chrono::milliseconds(30);
    }
    done.get();
}

void Core::run_between_frames()
{
    std::vector<std::function<void(ecs::registry&)>> functions;
    functions.swap(_reg.resource<ecs::EngineState>()->between_frames);
    if (functions.empty())
        return;
    run_long([&] {
        for (auto const& function : functions)
            function(_reg);
    });
}

void Core::process_library_requests()
{
    std::vector<ecs::LibraryRequest> requests;
    {
        auto state = _reg.resource<ecs::EngineState>();
        requests.swap(state->library_requests);
    }
    if (requests.empty())
        return;

    using Action = ecs::LibraryRequest::Action;
    run_long([&] { for (auto const& request : requests) {
        GameUnload const game = request.keep_game ? GameUnload::Keep : GameUnload::Unload;
        bool done = true;
        switch (request.action) {
            case Action::LoadPlugin: done = load_plugin(request.plugin); break;
            case Action::UnloadPlugin: done = unload_plugin(request.plugin, game); break;
            case Action::ReloadPlugin: done = reload_plugin(request.plugin, game); break;
            case Action::UnloadGame: unload_game(); break;
            case Action::ReloadGame: done = reload_game(); break;
        }
        if (!done)
            fprintf(stderr, "Library request on '%s' failed\n", request.plugin.c_str());
    } });
    finish_loads();
}

#ifdef SOLYPENGINE_EDITOR_TOOLS
void Core::refresh_systems()
{
    if (!_game || !_systems.is_due())
        return;
    _reg.begin_owner(kGameOwner);
    _systems.refresh(_reg);
    _reg.end_owner();
}
#endif

void Core::finish_loads()
{
    // Removals already laid the systems out again, not additions.
    _reg.systems().build_dependencies(false);
    std::vector<std::string> owners;
    owners.swap(_owners_loaded);
    for (auto const& owner : owners)
        _reg.run_startup_systems(owner);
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
    if (_headless) {
        std::signal(SIGINT, on_interrupt);
#ifdef _WIN32
        // Sleeps last about 15.6 ms steps otherwise, as long as a tick: ticks,
        // and the snapshots with them, would go in bursts. A window sets this
        // by itself.
        timeBeginPeriod(1);
#endif
    } else {
        load_renderer();
    }
    register_native_components();
    register_native_resources();
    register_native_events();
    register_native_systems();
    load_plugins();
    load_game();

    GameTime time;
    // Real time not simulated yet, in seconds.
    float accumulator = 0.0f;
    ecs::DrawnPlacements drawn;
    // When the next frame may start, see EngineState::max_fps.
    auto next_frame = std::chrono::steady_clock::now();

    _reg.systems().build_dependencies();
    _reg.run_startup_systems();
    // Their Startup systems just ran with everyone's.
    _owners_loaded.clear();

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
            time_scale = state->effective_time_scale();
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
                time_scale = state->effective_time_scale();
#ifdef SOLYPENGINE_EDITOR_TOOLS
                if (state->frozen && state->frozen_steps > 0) {
                    --state->frozen_steps;
                    time_scale = state->time_scale;
                }
#endif
                if (fixed_dt > 0.0f)
                    tick_dt = fixed_dt;
            }
            ecs::capture_previous_placements(_reg.get_components<ecs::GlobalTransform>());
            _reg.run_tick(tick_dt * time_scale);
            end_tick(i == 0);
        }
        {
            auto state = _reg.resource<ecs::EngineState>();
            state->tick_alpha = fixed_dt > 0.0f ? accumulator / fixed_dt : 0.0f;
            time_scale = state->effective_time_scale();
        }
        _reg.run_update_systems(dt * time_scale);
        // Drawn between the last two ticks (no fixed step: the last one).
        if (!_headless) {
            ecs::apply_interpolated_placements(_reg.get_components<ecs::GlobalTransform>(),
                fixed_dt > 0.0f ? accumulator / fixed_dt : 1.0f, &drawn);
            ecs::apply_drawn_rotations(_reg.get_components<ecs::GlobalTransform>(), _reg.get_components<ecs::DrawnRotation>(),
                [this](ecs::entity const& e) { return _reg.is_entity_valid(e); }, &drawn);
            anim::draw_poses(_reg.get_components<components3d::Pose>(), fixed_dt > 0.0f ? accumulator / fixed_dt : 1.0f);
        }
        _reg.run_graphics_systems(dt * time_scale);
        // Nobody to hear them.
        if (!_renderer)
            _reg.resource<audio::SoundQueue>()->take();
        if (!_headless)
            ecs::restore_tick_placements(_reg.get_components<ecs::GlobalTransform>(), &drawn);
        run_between_frames();
        // No system running: plugins and the game can come and go.
        process_library_requests();
#ifdef SOLYPENGINE_EDITOR_TOOLS
        refresh_systems();
#endif

        // Counted from when this frame was due rather than from now: one
        // sleeping a bit too long is made up for by the next. A frame that
        // is late for real starts the count over, with no burst after it.
        if (float const max_fps = _reg.resource<ecs::EngineState>()->max_fps; !_headless && max_fps > 0.0f) {
            next_frame += std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double>(1.0 / max_fps));
            auto const now = std::chrono::steady_clock::now();
            if (next_frame > now)
                std::this_thread::sleep_until(next_frame);
            else
                next_frame = now;
        }

        // Nothing to draw, so nothing to do until the next tick is due.
        if (_headless && fixed_dt > 0.0f && fixed_dt > accumulator)
            std::this_thread::sleep_for(std::chrono::duration<float>(fixed_dt - accumulator));
    }
    _reg.run_shutdown_systems();

    // While their libraries are still loaded: what they registered is
    // destroyed by their own code. Plugins latest first, each one taking
    // its dependents along.
    unload_game();
    while (!_plugin_names.empty())
        unload_plugin(_plugin_names.back());
}

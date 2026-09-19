#include "Core.hpp"
#include "audio/AudioSource.hpp"
#include "audio/MusicSource.hpp"
#include "graphics/components2d.hpp"
#include "graphics/RendererEntryPoint.hpp"
#include "nativesytems/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "nativesytems/TransformSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Event.hpp"
#include "ecs/Registry.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"

#include <cstdio>
#include <iostream>
#include <limits>
#include <memory>
#include <chrono>

using Clock = std::chrono::steady_clock;

Core::Core()
{
    SafeDirectoryLister list;

    try {
        list.open("./games", false);
        while (list.isGood()) {
            std::string entry = list.get();
            if (entry.ends_with(".so"))
                _available_library.push_back(entry);
        }
    } catch (IDirectoryLister::OpenFailureException const&) {
    }

    if (_available_library.empty()) {
        printf("No game found in ./games\n");
    } else {
        for (auto &str : _available_library) {
            printf("Game found: %s\n", str.c_str());
        }
    }

    _renderer = starter();
}

void Core::register_native_components()
{
    _reg.register_component<ecs::GlobalTransform>();
    _reg.register_component<ecs::Transform>();
    _reg.register_component<components2d::Sprite>();
    _reg.register_component<components2d::Text>();
    _reg.register_component<components2d::Visibility>();
    _reg.register_component<components2d::Circle>();
    _reg.register_component<components2d::Rect>();
    _reg.register_component<audio::AudioSource>();
    _reg.register_component<audio::MusicSource>();
}

void Core::register_native_resources()
{
    _reg.emplace_resource<renderer::WindowInfo>(1280, 720, "Engine");
    _reg.emplace_resource<ecs::EngineState>();
    _reg.emplace_resource<ecs::Event<input::KeyEvent>>();
    _reg.emplace_resource<ecs::Event<input::CursorMovedEvent>>();
    _reg.emplace_resource<input::ButtonInput<input::KeyCode>>();
}

void Core::register_native_systems()
{
    _reg.systems().add_system(_renderer->get_init_window_system());
    _reg.systems().add_system(_renderer->get_close_window_system());
    _reg.systems().add_system(_renderer->get_render_system());
    _reg.systems().add_system(_renderer->get_input_system());
    _reg.systems().add_system(_renderer->get_audio_system());
    _reg.systems().add_system(std::make_unique<TransformSystem>());
}

void Core::load_game()
{
    if (_available_library.empty())
        return;

    std::string chosen = _available_library.front();

    if (_available_library.size() > 1) {
        printf("Available games:\n");
        for (size_t i = 0; i < _available_library.size(); ++i) {
            printf("  %zu: %s\n", i + 1, _available_library[i].c_str());
        }

        std::size_t choice = 0;
        do {
            printf("Select a game [1-%zu]: ", _available_library.size());
            fflush(stdout);
            if (!(std::cin >> choice)) {
                std::cin.clear();
                std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
                choice = 0;
            }
        } while (choice < 1 || choice > _available_library.size());

        chosen = _available_library[choice - 1];
    }

    try {
        _game_loader.open("./games/" + chosen);
        _game = _game_loader.getSym("starter");
        printf("Loaded game: %s\n", _game->name.c_str());
        _game->on_init(_reg);
    } catch (DLLdr::DLLoaderException const& e) {
        printf("Failed to load game '%s': %s\n", chosen.c_str(), e.what());
    }
}

#include "ecs/TestSystems.hpp"

void Core::run()
{
    register_native_components();
    register_native_resources();
    register_native_systems();
    load_game();

    GameTime time;

    _reg.systems().build_dependencies();
    _reg.run_startup_systems();

    while (!_reg.resource<ecs::EngineState>()->should_stop) {
        time.tick();
        float dt = time.delta_time();
        _reg.run_systems(dt);
    }
    _reg.run_shutdown_systems();
}

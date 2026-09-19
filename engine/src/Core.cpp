#include "Core.hpp"
#include "ecs/Command.hpp"
#include "ecs/Entity.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "graphics/RendererEntryPoint.hpp"
#include "nativesytems/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "nativesytems/TransformSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Registry.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "graphics/WindowInfo.hpp"

#include <cstdio>
#include <iostream>
#include <limits>
#include <memory>
#include <raylib.h>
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

Vec3 getPosition(const Mat4& m)
{
    return {
        m[3][0],
        m[3][1],
        m[3][2]
    };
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
}

void Core::register_native_resources()
{
    _reg.emplace_resource<renderer::WindowInfo>(1280, 720, "Engine");
    _reg.emplace_resource<ecs::EngineState>();
}

void Core::register_native_systems()
{
    _reg.systems().add_system(_renderer->get_init_window_system());
    _reg.systems().add_system(_renderer->get_close_window_system());
    _reg.systems().add_system(_renderer->get_render_system());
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
    } catch (DLLdr::DLLoaderException const& e) {
        printf("Failed to load game '%s': %s\n", chosen.c_str(), e.what());
    }
}

#include "ecs/TestSystems.hpp"

void Core::run()
{
    load_game();
    register_native_components();
    register_native_resources();
    register_native_systems();
    ecs::entity child1 = _reg.create_entity();
    ecs::entity child2 = _reg.create_entity();
    ecs::entity parent = _reg.create_entity();
    _reg.emplace_component<ecs::GlobalTransform>(parent);
    _reg.emplace_component<ecs::GlobalTransform>(child1);
    _reg.emplace_component<ecs::GlobalTransform>(child2);
    _reg.get_components<ecs::GlobalTransform>()[child1]->_parent = parent;
    _reg.get_components<ecs::GlobalTransform>()[child2]->_parent = parent;
    _reg.emplace_component<ecs::Transform>(parent);
    _reg.emplace_component<ecs::Transform>(child1);
    _reg.emplace_component<ecs::Transform>(child2);
    _reg.get_components<ecs::Transform>()[parent]->set_local_position({100.f, 100.f, 100.f});
    _reg.get_components<ecs::Transform>()[child1]->set_local_position({60.f, 0.f, 0.f});
    _reg.get_components<ecs::Transform>()[child2]->set_local_position({0.f, 30.f, 0.f});
    _reg.emplace_component<components2d::Circle>(child1, 8, renderer::Color::Green);
    _reg.emplace_component<components2d::Circle>(child2, 6, renderer::Color::Blue);
    _reg.emplace_component<components2d::Circle>(parent, 10, renderer::Color::Red);

    GameTime time;
    const float speed = 50.0f;

    _reg.systems().build_dependencies();
    _reg.run_startup_systems();

    while (!_reg.resource<ecs::EngineState>()->should_stop) {
        time.tick();
        float dt = time.delta_time();
        _reg.run_systems(dt);

        {
            Vec3 pos = _reg.get_components<ecs::Transform>()[parent]->get_local_position();
            if (IsKeyDown(KEY_RIGHT)) pos.x += speed * dt;
            if (IsKeyDown(KEY_LEFT))  pos.x -= speed * dt;
            if (IsKeyDown(KEY_UP))    pos.y -= speed * dt; // écran: y vers le haut
            if (IsKeyDown(KEY_DOWN))  pos.y += speed * dt;
            _reg.get_components<ecs::Transform>()[parent]->set_local_position(pos);
        }

        {
            Vec3 pos = _reg.get_components<ecs::Transform>()[child1]->get_local_position();
            if (IsKeyDown(KEY_D)) pos.x += speed * dt;
            if (IsKeyDown(KEY_A)) pos.x -= speed * dt;
            if (IsKeyDown(KEY_W)) pos.y -= speed * dt;
            if (IsKeyDown(KEY_S)) pos.y += speed * dt;
            _reg.get_components<ecs::Transform>()[child1]->set_local_position(pos);
        }

        {
            Vec3 pos = _reg.get_components<ecs::Transform>()[child2]->get_local_position();
            if (IsKeyDown(KEY_L)) pos.x += speed * dt;
            if (IsKeyDown(KEY_J)) pos.x -= speed * dt;
            if (IsKeyDown(KEY_I)) pos.y -= speed * dt;
            if (IsKeyDown(KEY_K)) pos.y += speed * dt;
            _reg.get_components<ecs::Transform>()[child2]->set_local_position(pos);
        }
    }
    _reg.run_shutdown_systems();
}

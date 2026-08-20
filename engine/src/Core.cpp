#include "Core.hpp"
#include "ecs/Command.hpp"
#include "ecs/Entity.hpp"
#include "ecs/SystemContext.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "nativesytems/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "nativesytems/TransformSystem.hpp"
#include "ecs/Registry.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"
#include "ecs/SystemRunner.hpp"
#include "ecs/SystemManager.hpp"

#include <cstdio>
#include <memory>
#include <raylib.h>
#include <chrono>

using Clock = std::chrono::steady_clock;

Core::Core()
{
    SafeDirectoryLister list;

    list.open(".", false);
    while (list.isGood()) {
        _available_library.push_back(list.get());
    }
    for (auto &str : _available_library) {
        printf("%s\n", str.c_str());
    }

    _renderer = std::make_unique<renderer::RaylibRenderer>();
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

void Core::register_native_systems()
{
    _reg.add_system(_renderer->get_render_system());
    _reg.add_system(std::make_unique<TransformSystem>());
}

#include "ecs/TestSystems.hpp"

void Core::run()
{
    ecs::SystemManager manager;
    ecs::SystemRunner runner(manager);

    auto id1 = manager.add_system(std::make_unique<test::DummySystem>("Dummy1", 2000));
    auto id2 = manager.add_system(std::make_unique<test::DummySystem>("Dummy2", 2000));
    auto id3 = manager.add_system(std::make_unique<test::DummySystem>("Dummy3", 2000));
    auto id4 = manager.add_system(std::make_unique<test::DummySystem>("Dummy4", 2000));
    auto id5 = manager.add_system(std::make_unique<test::DummySystem>("Dummy5", 2000));
    auto id6 = manager.add_system(std::make_unique<test::DummySystem>("Dummy6", 2000));

    id1.add_to_group("grp1");
    id2.add_to_group("grp1");
    id3.add_to_group("grp2");
    id4.add_to_group("grp2");

    auto grp1 = manager.declare_group("grp1");
    auto grp2 = manager.declare_group("grp2");

    grp1.depends_on(grp2);

    ecs::SystemContext syscon(_reg);
    ecs::Command command(_reg);
    runner.run(10, syscon, command);
    return;
    register_native_components();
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

    _renderer->init_window(1280, 720, "Engine");

    while (!_renderer->should_close()) {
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
    _renderer->close_window();
}

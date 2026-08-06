#include "Core.hpp"
#include "ecs/Entity.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "nativesytems/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "nativesytems/TransformSystem.hpp"
#include "ecs/Registry.hpp"
#include "game/GlobalTransform.hpp"
#include "game/Transform.hpp"

#include <raylib.h>
#include <chrono>

using Clock = std::chrono::steady_clock;

Core::Core()
{

    SafeDirectoryLister list;

    list.open(".", false);
    while (list.isGood()) {
        available_library.push_back(list.get());
    }
    for (auto &str : available_library) {
        printf("%s\n", str.c_str());
    }
}

Vec3 getPosition(const Mat4& m)
{
    return {
        m[3][0],
        m[3][1],
        m[3][2]
    };
}

void Core::run()
{
    ecs::registry reg;
    reg.register_component<ecs::GlobalTransform>();
    reg.register_component<ecs::Transform>();
    reg.register_component<components2d::Sprite>();
    reg.register_component<components2d::Text>();
    reg.register_component<components2d::Visibility>();
    reg.register_component<components2d::Circle>();
    reg.register_component<components2d::Rect>();


    ecs::entity child1 = reg.create_entity();
    ecs::entity child2 = reg.create_entity();
    ecs::entity parent = reg.create_entity();
    reg.emplace_component<ecs::GlobalTransform>(parent);
    reg.emplace_component<ecs::GlobalTransform>(child1);
    reg.emplace_component<ecs::GlobalTransform>(child2);
    reg.get_components<ecs::GlobalTransform>()[child1]->_parent = parent;
    reg.get_components<ecs::GlobalTransform>()[child2]->_parent = parent;
    reg.emplace_component<ecs::Transform>(parent);
    reg.emplace_component<ecs::Transform>(child1);
    reg.emplace_component<ecs::Transform>(child2);
    reg.get_components<ecs::Transform>()[parent]->set_local_position({100.f, 100.f, 100.f});
    reg.get_components<ecs::Transform>()[child1]->set_local_position({60.f, 0.f, 0.f});
    reg.get_components<ecs::Transform>()[child2]->set_local_position({0.f, 30.f, 0.f});
    reg.emplace_component<components2d::Circle>(child1, 8, renderer::Color::Green);
    reg.emplace_component<components2d::Circle>(child2, 6, renderer::Color::Blue);
    reg.emplace_component<components2d::Circle>(parent, 10, renderer::Color::Red);

    renderer::RaylibRenderer my_renderer;
    auto render_system = my_renderer.get_render_system();
    TransformSystem transformSystem;
    GameTime time;

    my_renderer.init_window(1280, 720, "Engine");
    while (!my_renderer.should_close()) {
        time.tick();
        float dt = time.delta_time();
        ecs::SystemContext ctx(reg);
        transformSystem.run(dt, ctx);
        render_system->run(dt, ctx);
    }

    return;

    const float speed = 3.0f;

    while (!WindowShouldClose())
    {
        time.tick();
        float dt = time.delta_time();

        {
            Vec3 pos = reg.get_components<ecs::Transform>()[parent]->get_local_position();
            if (IsKeyDown(KEY_RIGHT)) pos.x += speed * dt;
            if (IsKeyDown(KEY_LEFT))  pos.x -= speed * dt;
            if (IsKeyDown(KEY_UP))    pos.y -= speed * dt; // écran: y vers le haut
            if (IsKeyDown(KEY_DOWN))  pos.y += speed * dt;
            reg.get_components<ecs::Transform>()[parent]->set_local_position(pos);
        }

        {
            Vec3 pos = reg.get_components<ecs::Transform>()[child1]->get_local_position();
            if (IsKeyDown(KEY_D)) pos.x += speed * dt;
            if (IsKeyDown(KEY_A)) pos.x -= speed * dt;
            if (IsKeyDown(KEY_W)) pos.y -= speed * dt;
            if (IsKeyDown(KEY_S)) pos.y += speed * dt;
            reg.get_components<ecs::Transform>()[child1]->set_local_position(pos);
        }

        {
            Vec3 pos = reg.get_components<ecs::Transform>()[child2]->get_local_position();
            if (IsKeyDown(KEY_L)) pos.x += speed * dt;
            if (IsKeyDown(KEY_J)) pos.x -= speed * dt;
            if (IsKeyDown(KEY_I)) pos.y -= speed * dt;
            if (IsKeyDown(KEY_K)) pos.y += speed * dt;
            reg.get_components<ecs::Transform>()[child2]->set_local_position(pos);
        }

        ecs::SystemContext ctx(reg);
        transformSystem.run(dt, ctx);

        BeginDrawing();
        ClearBackground(BLACK);

        {
            auto p0 = getPosition(reg.get_components<ecs::GlobalTransform>()[parent]->matrix);
            auto p1 = getPosition(reg.get_components<ecs::GlobalTransform>()[child1]->matrix);
            auto p2 = getPosition(reg.get_components<ecs::GlobalTransform>()[child2]->matrix);

            DrawText(TextFormat("Parent : %.2f %.2f %.2f", p0.x, p0.y, p0.z), 20, 20, 20, WHITE);
            DrawText(TextFormat("Child1 : %.2f %.2f %.2f", p1.x, p1.y, p1.z), 20, 50, 20, WHITE);
            DrawText(TextFormat("Child2 : %.2f %.2f %.2f", p2.x, p2.y, p2.z), 20, 80, 20, WHITE);
            DrawText("Fleches: parent | WASD: child1 | IJKL: child2", 20, 680, 16, GRAY);
            DrawCircleV({p0.x * 50 + 400, p0.y * 50 + 300}, 10, RED);
            DrawCircleV({p1.x * 50 + 400, p1.y * 50 + 300}, 8, GREEN);
            DrawCircleV({p2.x * 50 + 400, p2.y * 50 + 300}, 6, BLUE);
        }
        {
            auto p0 = reg.get_components<ecs::Transform>()[parent]->get_local_position();
            auto p1 = reg.get_components<ecs::Transform>()[child1]->get_local_position();
            auto p2 = reg.get_components<ecs::Transform>()[child2]->get_local_position();

            DrawText(TextFormat("Parent : %.2f %.2f %.2f", p0.x, p0.y, p0.z), 20, 110, 20, WHITE);
            DrawText(TextFormat("Child1 : %.2f %.2f %.2f", p1.x, p1.y, p1.z), 20, 140, 20, WHITE);
            DrawText(TextFormat("Child2 : %.2f %.2f %.2f", p2.x, p2.y, p2.z), 20, 170, 20, WHITE);
            DrawText("Fleches: parent | WASD: child1 | IJKL: child2", 20, 680, 16, GRAY);
        }

        EndDrawing();
    }
    CloseWindow();
}

#include "Core.hpp"
#include "ecs/Entity.hpp"
#include "game/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "nativesytems/TransformSystem.hpp"
#include "public/ecs/Registry.hpp"
#include "utils/GlobalTransform.hpp"
#include "utils/Transform.hpp"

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

void text_test_render(void)
{
    DrawText("WASD = Move Parent", 10, 10, 20, WHITE);
    DrawText("Q/E = Rotate Parent", 10, 35, 20, WHITE);
    DrawText("R/F = Scale Parent", 10, 60, 20, WHITE);
    DrawText("Arrows = Move Sprite", 10, 100, 20, WHITE);
    DrawText("NumPad 4/6 = Rotate Sprite", 10, 125, 20, WHITE);
    DrawText("NumPad 8/2 = Scale Sprite", 10, 150, 20, WHITE);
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
    ecs::entity parent = reg.create_entity();
    ecs::entity child1 = reg.create_entity();
    ecs::entity child2 = reg.create_entity();
    reg.register_component<ecs::GlobalTransform>();
    reg.register_component<ecs::Transform>();
    reg.emplace_component<ecs::GlobalTransform>(parent);
    reg.emplace_component<ecs::GlobalTransform>(child1);
    reg.emplace_component<ecs::GlobalTransform>(child2);
    reg.get_components<ecs::GlobalTransform>()[child1]->_parent = parent;
    reg.get_components<ecs::GlobalTransform>()[child2]->_parent = parent;
    reg.emplace_component<ecs::Transform>(parent);
    reg.emplace_component<ecs::Transform>(child1);
    reg.emplace_component<ecs::Transform>(child2);
    reg.get_components<ecs::Transform>()[parent]->set_local_position({0.f, 0.f, 0.f});
    reg.get_components<ecs::Transform>()[child1]->set_local_position({2.f, 0.f, 0.f});
    reg.get_components<ecs::Transform>()[child2]->set_local_position({0.f, 1.f, 0.f});

    InitWindow(1280, 720, "Engine");
    GameTime time;
    TransformSystem transformSystem;

    const float speed = 3.0f;

    while (!WindowShouldClose())
    {
        time.Tick();
        float dt = time.DeltaTime();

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

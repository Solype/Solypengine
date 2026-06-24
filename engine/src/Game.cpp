#include "private/Game.hpp"
#include "utils/Tick.hpp"

#include "Actor.hpp"
#include "public/2D/SpriteComponent2D.hpp"

#include <raylib.h>
#include <chrono>
#include <memory>

using Clock = std::chrono::steady_clock;

void Game::Run()
{

    auto actor = std::make_unique<Actor>();

    auto sprite = std::make_unique<Transform2D>();
    auto transform = std::make_unique<Transform2D>();

    transform->set_local_position({400.0f, 300.0f});

    // sprite->load_texture("content/player.png");
    sprite->set_local_position({ 100.0f, 100.0f });
    sprite->attach_to(transform.get());

    Transform2D parent;
    Transform2D child;
    parent.set_local_position({100,0});
    parent.set_local_rotation(90);

    child.set_local_position({50,0});
    child.attach_to(&parent);

    printf(
        "child = %f %f\n",
        child.get_world_position().x,
        child.get_world_position().y
    );

    Matrix m = parent.get_world_matrix();

    printf(
        "m0=%f m1=%f m4=%f m5=%f\n",
        m.m0,
        m.m1,
        m.m4,
        m.m5
    );

    Matrix parentWorld = parent.get_world_matrix();
    Matrix childLocal  = child.get_local_matrix();

    Matrix combined =
        MatrixMultiply(
            childLocal,
            parentWorld
        );

    Vector3 p =
        Vector3Transform(
            {0,0,0},
            combined
        );

    printf(
        "combined = %f %f\n",
        p.x,
        p.y
    );
    // return;
    InitWindow(1280, 720, "Engine");

    Transform2D* transformPtr = transform.get();
    Transform2D* spritePtr = sprite.get();

    actor->add_component(std::move(transform));
    actor->add_component(std::move(sprite));
    actors.push_back(std::move(actor));

    for (auto& actor : actors) {
        actor->begin_to_play();
    }

    GameTime time;

    while (!WindowShouldClose())
    {
        time.Tick();

        float dt = time.DeltaTime();

        //
        // Parent Transform
        //

        Vector2 parentPos = transformPtr->get_local_position();

        if (IsKeyDown(KEY_W))
            parentPos.y -= 300.0f * dt;

        if (IsKeyDown(KEY_S))
            parentPos.y += 300.0f * dt;

        if (IsKeyDown(KEY_A))
            parentPos.x -= 300.0f * dt;

        if (IsKeyDown(KEY_D))
            parentPos.x += 300.0f * dt;

        transformPtr->set_local_position(parentPos);

        if (IsKeyDown(KEY_Q))
            transformPtr->set_local_rotation(
                transformPtr->get_local_rotation()
                - 90.0f * dt
            );

        if (IsKeyDown(KEY_E))
            transformPtr->set_local_rotation(
                transformPtr->get_local_rotation()
                + 90.0f * dt
            );

        if (IsKeyDown(KEY_R))
        {
            Vector2 scale =
                transformPtr->get_local_scale();

            scale.x += dt;
            scale.y += dt;

            transformPtr->set_local_scale(scale);
        }

        if (IsKeyDown(KEY_F))
        {
            Vector2 scale =
                transformPtr->get_local_scale();

            scale.x -= dt;
            scale.y -= dt;

            transformPtr->set_local_scale(scale);
        }

        //
        // Child Transform (Sprite)
        //

        Vector2 spritePos =
            spritePtr->get_local_position();

        if (IsKeyDown(KEY_UP))
            spritePos.y -= 300.0f * dt;

        if (IsKeyDown(KEY_DOWN))
            spritePos.y += 300.0f * dt;

        if (IsKeyDown(KEY_LEFT))
            spritePos.x -= 300.0f * dt;

        if (IsKeyDown(KEY_RIGHT))
            spritePos.x += 300.0f * dt;

        spritePtr->set_local_position(spritePos);

        if (IsKeyDown(KEY_KP_4))
            spritePtr->set_local_rotation(
                spritePtr->get_local_rotation()
                - 90.0f * dt
            );

        if (IsKeyDown(KEY_KP_6))
            spritePtr->set_local_rotation(
                spritePtr->get_local_rotation()
                + 90.0f * dt
            );

        if (IsKeyDown(KEY_KP_8))
        {
            Vector2 scale =
                spritePtr->get_local_scale();

            scale.x += dt;
            scale.y += dt;

            spritePtr->set_local_scale(scale);
        }

        if (IsKeyDown(KEY_KP_2))
        {
            Vector2 scale =
                spritePtr->get_local_scale();

            scale.x -= dt;
            scale.y -= dt;

            spritePtr->set_local_scale(scale);
        }

        BeginDrawing();

        ClearBackground(BLACK);

        for (auto& actor : actors)
        {
            actor->tick(dt);
        }

        DrawText(
            "WASD = Move Parent",
            10,
            10,
            20,
            WHITE
        );

        DrawText(
            "Q/E = Rotate Parent",
            10,
            35,
            20,
            WHITE
        );

        DrawText(
            "R/F = Scale Parent",
            10,
            60,
            20,
            WHITE
        );

        DrawText(
            "Arrows = Move Sprite",
            10,
            100,
            20,
            WHITE
        );

        DrawText(
            "NumPad 4/6 = Rotate Sprite",
            10,
            125,
            20,
            WHITE
        );

        DrawText(
            "NumPad 8/2 = Scale Sprite",
            10,
            150,
            20,
            WHITE
        );

        EndDrawing();
    }

    CloseWindow();
}

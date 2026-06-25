#include "private/GameInstance.hpp"
#include "utils/Tick.hpp"

#include "public/primitives/Actor.hpp"
#include "public/2D/SpriteComponent2D.hpp"
#include "public/Common.hpp"

#include <raylib.h>
#include <chrono>
#include <memory>

using Clock = std::chrono::steady_clock;

GameInstance::GameInstance()
{
    getRenderer = [this](){ return &this->game_renderer; };
    whoami = [this](){ return this->myonlineid; };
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

void GameInstance::Run()
{
    InitWindow(1280, 720, "Engine");

    auto actor = create_actor<Actor>();

    Transform2D* transformPtr = create_component<Transform2D>(actor.get());
    SpriteComponent2D* spritePtr = create_component<SpriteComponent2D>(actor.get());

    transformPtr->set_local_position({400.0f, 300.0f});
    spritePtr->load_texture("content/player.png");
    spritePtr->set_local_position({ 100.0f, 100.0f });
    spritePtr->attach_to(transformPtr);

    actors.push_back(std::move(actor));

    for (auto& actor : actors) {
        actor->begin_to_play();
    }

    GameTime time;

    game_renderer.register_to_render(text_test_render);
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

        for (auto& actor : actors)
        {
            actor->tick(dt);
        }
        game_renderer.render();

    }

    CloseWindow();
}

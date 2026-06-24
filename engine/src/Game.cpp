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
    InitWindow(1280, 720, "Engine");

    auto actor = std::make_unique<Actor>();

    auto sprite = std::make_unique<SpriteComponent2D>();
    auto transform = std::make_unique<Transform2D>();

    transform->set_local_position({400.0f, 300.0f});

    sprite->load_texture("content/player.png");
    sprite->set_local_position({ 400.0f, 300.0f });
    sprite->attach_to(transform.get());


    Transform2D* transformPtr = transform.get();
    SpriteComponent2D* spritePtr = sprite.get();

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

        BeginDrawing();

        ClearBackground(BLACK);

        for (auto& actor : actors)
        {
            actor->tick(time.DeltaTime());
        }

        EndDrawing();
    }

    CloseWindow();
}

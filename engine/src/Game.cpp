#include "private/Game.hpp"
#include "utils/Tick.hpp"
#include <raylib.h>
#include <chrono>

using Clock = std::chrono::steady_clock;


void Application::Run()
{
    InitWindow(1280, 720, "Engine");

    for (auto& actor : actors) {
        actor->begin_to_play();
    }
    GameTime time;

    while (!WindowShouldClose()) {
        time.Tick();

        BeginDrawing();

        for (auto& actor : actors) {
            actor->tick(time.DeltaTime());
        }

        EndDrawing();
    }

    CloseWindow();
}

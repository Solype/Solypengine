#include "Game.hpp"
#include <raylib.h>

void Application::Run()
{
    InitWindow(1280, 720, "Engine");

    while (!WindowShouldClose())
    {
        BeginDrawing();
        ClearBackground(BLACK);
        EndDrawing();
    }

    CloseWindow();
}

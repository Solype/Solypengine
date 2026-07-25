#include "Core.hpp"
#include "game/utils/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "public/EngineAPI.hpp"
#include "public/ecs/Registry.hpp"
#include "public/ecs/SystemContext.hpp"

#include <raylib.h>
#include <chrono>
#include <memory>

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


void Core::Run()
{
    InitWindow(1280, 720, "Engine");
    GameTime time;

    ecs::registry reg;

    while (!should_stop_game)
    {
        time.Tick();

        float dt = time.DeltaTime();

    }

    CloseWindow();
}

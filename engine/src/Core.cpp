#include "Core.hpp"
#include "game/utils/Tick.hpp"
#include "environment/directorylister/SafeDirectoryLister.hpp"

#include "public/EngineAPI.hpp"
#include "private/ecs/Registry.hpp"
#include "public/ecs/SystemContext.hpp"

#include <raylib.h>
#include <chrono>
#include <memory>

using Clock = std::chrono::steady_clock;

Core::Core()
{
    // getRenderer = [this](){ return &this->game_renderer; };
    // getWorld = [this]() { return &this->current_world; };
    // whoami = [this](){ return this->my_online_id; };
    // Quit = [this]() { return this->should_stop_game = true; };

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

int function();


void Core::Run()
{
    InitWindow(1280, 720, "Engine");
    GameTime time;

    // game_renderer.register_to_render(text_test_render);
    while (!WindowShouldClose() && !should_stop_game)
    {
        time.Tick();

        float dt = time.DeltaTime();
    }

    CloseWindow();
}

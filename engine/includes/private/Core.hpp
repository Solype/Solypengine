#pragma once

#include <memory>
#include <unordered_set>
#include "public/World.hpp"
#include "private/game/Renderer.hpp"

class Core
{
    public:
        Core();
        void Run();

    private:
        // ----------- GLOB ----------- // 
        bool should_stop_game = false;
        std::vector<std::string> available_library;

        // ----------- GAME ----------- //
        size_t my_online_id;
        Renderer game_renderer;
        World current_world;
};

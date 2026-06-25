#pragma once

#include <memory>
#include <unordered_set>
#include "public/World.hpp"
#include "private/Renderer.hpp"

class GameInstance
{
    public:
        GameInstance();
        void Run();

    private:
        size_t myonlineid;
        Renderer game_renderer;
        World current_world;
};

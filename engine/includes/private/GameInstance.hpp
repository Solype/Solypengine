#pragma once

#include <memory>
#include <unordered_set>
#include "public/primitives/Actor.hpp"
#include "private/Renderer.hpp"

class GameInstance
{
    public:
        GameInstance();
        void Run();

    private:
        std::vector<std::unique_ptr<Actor>> actors;
        std::unordered_set<unsigned int> unused_actors;

        size_t myonlineid;
        Renderer game_renderer;
};

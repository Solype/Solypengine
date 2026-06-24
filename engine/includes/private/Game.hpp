#pragma once

#include <memory>
#include <unordered_set>
#include "Actor.hpp"

class Game
{
    public:
        void Run();

    private:
        std::vector<std::unique_ptr<Actor>> actors;
        std::unordered_set<unsigned int> unused_actors;
};

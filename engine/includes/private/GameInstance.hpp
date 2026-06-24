#pragma once

#include <memory>
#include <unordered_set>
#include "public/primitives/Actor.hpp"

class GameInstance
{
    public:
        void Run();

    private:
        std::vector<std::unique_ptr<Actor>> actors;
        std::unordered_set<unsigned int> unused_actors;
};

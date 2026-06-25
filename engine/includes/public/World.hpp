#pragma once

#include <memory>
#include <unordered_set>
#include <functional>
#include "primitives/Actor.hpp"
#include "primitives/Object.hpp"

class World
{
    public:
        ~World() = default;
        void tick(float deltatime);

        template <typename T, typename... Args>
        T *spawn_actor(Args&&... args);

    private:
        std::vector<std::unique_ptr<Actor>> actors;
        std::unordered_set<unsigned int> unused_actors;
};

#include "World.tpp"

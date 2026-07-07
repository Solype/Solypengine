#pragma once

#include <memory>
#include <unordered_set>
#include <functional>
#include <any>
#include "primitives/Actor.hpp"
#include "primitives/Object.hpp"

class World : public Object
{
    public:
        ~World() = default;
        void tick(float deltatime) override;
        void begin_to_play() override;

        template <typename T, typename... Args>
        T *spawn_actor(Args&&... args);

        template <typename T, typename... Args>
        T *register_ressource(std::string const &name, Args&&... args);

        template <typename T>
        T *get_ressource(std::string const &name);

    private:
        std::vector<std::unique_ptr<Actor>> actors;
        std::unordered_set<unsigned int> unused_actors;
};

#include "World.tpp"

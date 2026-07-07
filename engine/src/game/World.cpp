#include "public/World.hpp"

void World::begin_to_play()
{
    for (auto &actor : actors) {
        actor->begin_to_play();
    }
}

void World::tick(float deltatime)
{
    for (auto &actor : actors) {
        actor->tick(deltatime);
    }
}

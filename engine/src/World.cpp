#include "public/World.hpp"

void World::tick(float deltatime)
{
    for (auto &actor : actors) {
        actor->tick(deltatime);
    }
}

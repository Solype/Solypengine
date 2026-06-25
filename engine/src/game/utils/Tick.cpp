#include "private/game/utils/Tick.hpp"

GameTime::GameTime()
{
    previousTime = std::chrono::steady_clock::now();
}

void GameTime::Tick()
{
    auto currentTime = std::chrono::steady_clock::now();

    deltaTime = std::chrono::duration<float>(
        currentTime - previousTime
    ).count();

    previousTime = currentTime;
}

float GameTime::DeltaTime() const
{
    return deltaTime;
}

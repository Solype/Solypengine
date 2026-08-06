#include "nativesytems/Tick.hpp"

GameTime::GameTime()
{
    previousTime = std::chrono::steady_clock::now();
}

void GameTime::tick()
{
    auto currentTime = std::chrono::steady_clock::now();

    _delta_time = std::chrono::duration<float>(
        currentTime - previousTime
    ).count();

    previousTime = currentTime;
}

float GameTime::delta_time() const
{
    return _delta_time;
}

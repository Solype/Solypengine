#pragma once

#include <chrono>

class GameTime
{
public:
    GameTime();
    ~GameTime() = default;

    void Tick();

    float DeltaTime() const;

private:
    float deltaTime = 0.0f;

    std::chrono::steady_clock::time_point previousTime;
};

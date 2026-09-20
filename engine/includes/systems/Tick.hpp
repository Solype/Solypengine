#pragma once

#include <chrono>

class GameTime
{
public:
    GameTime();
    ~GameTime() = default;

    void tick();

    float delta_time() const;

private:
    float _delta_time = 0.0f;

    std::chrono::steady_clock::time_point previousTime;
};

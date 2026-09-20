#pragma once

#include "GameInterface.hpp"

class BulletHellGame : public GameInterface {
public:
    void on_init(ecs::registry& reg) override;
};

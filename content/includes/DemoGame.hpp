#pragma once

#include "GameInterface.hpp"

class DemoGame : public GameInterface {
public:
    void on_init(ecs::registry& reg) override;
};

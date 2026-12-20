#pragma once

#include "GameInterface.hpp"

class TacticalGame : public GameInterface {
public:
    void on_init(ecs::registry& reg) override;
};

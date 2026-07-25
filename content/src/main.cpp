#include <iostream>
#include <EngineAPI.hpp>
#include <GameInterface.hpp>
#include <memory>
#include "ecs/ISystem.hpp"


extern "C"
std::unique_ptr<GameInterface> starter()
{
    return std::make_unique<GameInterface>();
}

class MySys : public ecs::ISystem
{
    void run(float deltatime, ecs::SystemContext &syscon) override
    {
        printf("bonjour !\n");
    }
};

#include <iostream>
#include <EngineAPI.hpp>
#include <GameInterface.hpp>
#include <memory>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    return std::make_unique<GameInterface>();
}

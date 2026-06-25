#include <iostream>
#include <primitives/Object.hpp>
#include <Common.hpp>
#include <GameInterface.hpp>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    return std::make_unique<GameInterface>();
}

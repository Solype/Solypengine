#include "DemoGame.hpp"
#include <memory>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<DemoGame>();
    game->name = "Demo";
    return game;
}

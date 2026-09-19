#include "DemoGame.hpp"
#include <memory>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<DemoGame>();
    game->name = "Catch the Dot";
    return game;
}

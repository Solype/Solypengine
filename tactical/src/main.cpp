#include "TacticalGame.hpp"
#include <memory>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<TacticalGame>();
    game->name = "Tactical";
    game->plugins = { "physics", "network", "ui" };
    return game;
}

#include "BulletHellGame.hpp"
#include <memory>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<BulletHellGame>();
    game->name = "Bullet Hell";
    // Linked in bullethell/CMakeLists.txt: their components and resources
    // are the game's (network: players replicated, see NetPlayers.hpp).
    game->plugins = { "physics", "network", "scenes", "ui" };
    return game;
}

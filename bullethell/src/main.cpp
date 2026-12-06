#include "BulletHellGame.hpp"
#include <memory>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<BulletHellGame>();
    game->name = "Bullet Hell";
    // Linked in bullethell/CMakeLists.txt: their components and resources
    // are the game's (network: only the F3 readout so far).
    game->plugins = { "physics", "network" };
    return game;
}

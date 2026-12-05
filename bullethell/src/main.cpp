#include "BulletHellGame.hpp"
#include <memory>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<BulletHellGame>();
    game->name = "Bullet Hell";
    // Linked in bullethell/CMakeLists.txt: its components are the game's.
    game->plugins = { "physics" };
    return game;
}

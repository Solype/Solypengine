#include "BulletHellGame.hpp"
#include <memory>

extern "C"
std::unique_ptr<GameInterface> starter()
{
    auto game = std::make_unique<BulletHellGame>();
    game->name = "Bullet Hell";
    return game;
}

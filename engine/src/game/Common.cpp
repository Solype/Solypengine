#include <functional>
#include "World.hpp"

std::function<size_t(void)> whoami;
std::function<World *(void)> getWorld;
std::function<void(void)> Quit;

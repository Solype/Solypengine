#include <unordered_map>
#include <string>
#include "World.hpp"

struct GameInterface
{
    ~GameInterface() = default;
    std::string name;
    std::unordered_map<std::string, World> levels;
    std::string starting_level;
};

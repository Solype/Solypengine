#include <unordered_map>
#include <string>
#include <any>
#include "World.hpp"

struct GameInterface
{
    ~GameInterface() = default;
    std::string name;
    std::unordered_map<std::string, std::unique_ptr<World>> levels;
    std::string starting_level;
};

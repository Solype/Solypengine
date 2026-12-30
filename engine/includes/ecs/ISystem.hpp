#pragma once




#include <unordered_set>
#include <typeindex>
#include "SystemCategory.hpp"
namespace ecs {
class SystemContext;
class SystemRunner;
class Command;

class ISystem
{
public:
    virtual ~ISystem() = default;
    virtual void run(float deltatime, SystemContext &syscon, Command &command) = 0;
    virtual std::unordered_set<std::type_index>get_write_dependencies() = 0;
    virtual std::unordered_set<std::type_index>get_read_dependencies() = 0;
    virtual SystemCategory get_category() const { return SystemCategory::Game; }
};

}

#pragma once




#include <unordered_set>
#include <typeindex>
namespace ecs {
class SystemContext;
class SystemRunner;

class ISystem
{
public:
    virtual ~ISystem() = default;
    virtual void run(float deltatime, SystemContext &syscon) = 0;
    virtual std::unordered_set<std::type_index>get_dependencies() = 0;
};

}

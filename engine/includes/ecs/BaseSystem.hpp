#pragma once

#include "ecs/ISystem.hpp"
#include "ecs/SystemAccessor.hpp"
#include <typeindex>
#include <unordered_set>

namespace ecs {

template<typename ...Components>
class BaseSystem : public ecs::ISystem
{
public:
    void run(float dt, SystemContext &sys_con) override;
    std::unordered_set<std::type_index> get_dependencies(void) override;
    virtual void execute(float dt, SystemAccessor<Components...>) = 0;
};

}

#include "BaseSystem.tpp"

#pragma once

#include "ecs/Command.hpp"
#include "ecs/ISystem.hpp"
#include "ecs/SystemAccessor.hpp"
#include <typeindex>
#include <unordered_set>

namespace ecs {

template<typename ...Components>
class BaseSystem : public ecs::ISystem
{
public:
    using Accessor = SystemAccessor<Components...>;

    void run(float dt, SystemContext &sys_con, Command &command) override;
    std::unordered_set<std::type_index> get_dependencies(void) override;
    virtual void execute(float dt, Accessor, Command &command) = 0;
};

}

#include "templates/BaseSystem.tpp"

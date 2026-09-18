#pragma once

#include "ecs/Command.hpp"
#include "ecs/ISystem.hpp"
#include "ecs/SystemAccessor.hpp"
#include "ecs/TypeList.hpp"
#include <typeindex>
#include <unordered_set>

namespace ecs {

template<typename ComponentList, typename ResourceList = ecs::Resources<>>
class BaseSystem;

// A system declares the components AND resources it touches as part of its
// type — e.g. BaseSystem<Components<A, B>, Resources<C>> — so both are
// picked up automatically by get_dependencies() and fed into the same
// conflict-based parallel layering in SystemManager, with no extra manual
// wiring needed. Resources default to none, so a components-only system is
// just BaseSystem<Components<A, B>>.
template<typename... Components, typename... Resources>
class BaseSystem<ecs::Components<Components...>, ecs::Resources<Resources...>> : public ecs::ISystem
{
public:
    using Accessor = SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>>;

    void run(float dt, SystemContext &sys_con, Command &command) override;
    std::unordered_set<std::type_index> get_dependencies(void) override;
    virtual void execute(float dt, Accessor, Command &command) = 0;
};

}

#include "templates/BaseSystem.tpp"

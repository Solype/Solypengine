#pragma once

#include "ecs/Command.hpp"
#include "ecs/ISystem.hpp"
#include "ecs/SystemAccessor.hpp"
#include "ecs/TypeList.hpp"
#include <typeindex>
#include <unordered_set>

namespace ecs {

template<typename ComponentList, typename ResourceList = ecs::Resources<>, typename EventList = ecs::Events<>>
class BaseSystem;

// A system declares the components, resources and events it touches as
// part of its type — e.g. BaseSystem<Components<A, B>, Resources<C>,
// Events<D>> — components feed get_dependencies() and the scheduler's
// conflict-based parallel layering; resources and events don't (see
// get_dependencies() below), but declaring them still gates access
// through SystemAccessor's static_asserts. Resources/Events default to
// none, so a components-only system is just BaseSystem<Components<A, B>>.
template<typename... Components, typename... Resources, typename... Events>
class BaseSystem<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>> : public ecs::ISystem
{
public:
    using Accessor = SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>;

    void run(float dt, SystemContext &sys_con, Command &command) override;
    std::unordered_set<std::type_index> get_dependencies(void) override;
    virtual void execute(float dt, Accessor, Command &command) = 0;
};

}

#include "templates/BaseSystem.tpp"

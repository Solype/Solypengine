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
// part of its type — e.g. BaseSystem<Components<RdComp<A>, RWComp<B>>,
// Resources<C>, Events<D>> — components feed get_read_dependencies(),
// get_write_dependencies() and the scheduler's conflict-based parallel
// layering: systems that only read a component may run together, one that
// writes it runs apart from all the others that have it. Resources and
// events don't (see BaseSystem.tpp), but declaring them still gates access
// through SystemAccessor's static_asserts. Resources/Events default to
// none, so a components-only system is just
// BaseSystem<Components<RdComp<A>, RWComp<B>>>.
template<typename... Read, typename... Write, typename... Resources, typename... Events>
class BaseSystem<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>> : public ecs::ISystem
{
public:
    using Accessor = SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>;

    void run(float dt, SystemContext &sys_con, Command &command) override;
    std::unordered_set<std::type_index> get_write_dependencies(void) override;
    std::unordered_set<std::type_index> get_read_dependencies(void) override;
    virtual void execute(float dt, Accessor, Command &command) = 0;
};

}

#include "templates/BaseSystem.tpp"

#pragma once

namespace ecs {

// Tag types grouping a system's declared component and resource
// dependencies, so BaseSystem/SystemAccessor can take two independent
// parameter packs: BaseSystem<Components<A, B>, Resources<C>>.
template<typename... Ts>
struct Components {};

template<typename... Ts>
struct Resources {};

}

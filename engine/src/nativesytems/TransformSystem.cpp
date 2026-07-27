#include "nativesytems/TransformSystem.hpp"
#include "Transform.hpp"
#include "ecs/SystemContext.hpp"

void TransformSystem::run(float delta_t, ecs::SystemContext &sys_con)
{
    for (auto [e, transform, global] : sys_con.query<Transform, GlobalTransform>()) {

    }
}

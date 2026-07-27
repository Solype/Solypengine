#include "nativesytems/TransformSystem.hpp"
#include "public/utils/Transform.hpp"
#include "public/utils/GlobalTransform.hpp"
#include "ecs/SystemContext.hpp"
#include "utils/GlobalTransform.hpp"

void TransformSystem::run(float delta_t, ecs::SystemContext &sys_con)
{
    for (auto [e, transform, global] : sys_con.query<Transform, GlobalTransform>()) {

    }
}

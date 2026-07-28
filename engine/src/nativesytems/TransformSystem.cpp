#include "nativesytems/TransformSystem.hpp"
#include "ecs/Entity.hpp"
#include "public/utils/Transform.hpp"
#include "public/utils/GlobalTransform.hpp"
#include "ecs/SystemContext.hpp"
#include "utils/GlobalTransform.hpp"

void TransformSystem::run(float, ecs::SystemContext& sys_con)
{
    for (auto [entity, local] : sys_con.query<ecs::Transform>())
    {
        ecs::GlobalTransform &global = sys_con.force_get<ecs::GlobalTransform>(entity);

        if (!global._parent) {
            global.matrix = local.get_local_matrix();
        }
        else if (auto parentGlobal = sys_con.get<ecs::GlobalTransform>(*global._parent)) {
            global.matrix = parentGlobal->matrix * local.get_local_matrix();
        }
        else {
            global.matrix = local.get_local_matrix();
        }
    }
}

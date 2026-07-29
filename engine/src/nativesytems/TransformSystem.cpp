#include "nativesytems/TransformSystem.hpp"
#include "game/Transform.hpp"
#include "game/GlobalTransform.hpp"
#include "ecs/SystemContext.hpp"
#include <cstdio>
#include <unordered_set>

void TransformSystem::run(float, ecs::SystemContext& sys_con)
{
    std::unordered_set<ecs::entity> updated_this_frame;
    printf("running system\n");

    for (auto [entity, local] : sys_con.query<ecs::Transform>())
    {
        ecs::GlobalTransform &global = sys_con.force_get<ecs::GlobalTransform>(entity);

        bool has_parent = static_cast<bool>(global._parent);
        bool parent_updated = has_parent && updated_this_frame.count(*global._parent) > 0;

        if (local.is_dirty() || parent_updated) {
            local.reset_dirty();
            printf("update current %d %d\n", local.is_dirty(), parent_updated);
            updated_this_frame.insert(entity);
            if (!has_parent) {
                global.matrix = local.get_local_matrix();
            } else if (auto parent_global = sys_con.get<ecs::GlobalTransform>(*global._parent)) {
                global.matrix = parent_global->matrix * local.get_local_matrix();
            } else {
                global.matrix = local.get_local_matrix();
            }
        }
    }
}

#include "nativesytems/TransformSystem.hpp"
#include "game/Transform.hpp"
#include "game/GlobalTransform.hpp"
#include <unordered_set>

void TransformSystem::execute(float, ecs::SystemAccessor<ecs::GlobalTransform, ecs::Transform> sys_con)
{
    std::unordered_set<ecs::entity> updated_this_frame;

    for (auto [entity, local] : sys_con.query<ecs::Transform>())
    {
        auto &opt = sys_con.get<ecs::GlobalTransform>(entity);
        ecs::GlobalTransform to_insert;
        ecs::GlobalTransform &global = (opt) ? *opt : to_insert;

        bool has_parent = static_cast<bool>(global._parent) && sys_con.is_entity_valid(global._parent.value());
        bool parent_updated = has_parent && updated_this_frame.count(*global._parent) > 0;

        if (local.is_dirty() || parent_updated)
        {
            local.reset_dirty();
            updated_this_frame.insert(entity);

            if (!has_parent) {
                global.matrix = local.get_local_matrix();
            } else if (auto parent_global = sys_con.get<ecs::GlobalTransform>(*global._parent)) {
                global.matrix = parent_global->matrix * local.get_local_matrix();
            } else {
                global.matrix = local.get_local_matrix();
            }
        }

        if (!opt) {
            sys_con.command().add_component<ecs::GlobalTransform>(entity, to_insert);
        }
    }
}

#include "systems/TransformSystem.hpp"
#include "ecs/Command.hpp"
#include "components/Transform.hpp"
#include "components/GlobalTransform.hpp"

void TransformSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    std::unordered_map<ecs::entity, bool> resolved;
    std::unordered_set<ecs::entity> resolving;

    for (auto [entity, local] : sys_con.query<ecs::Transform>())
        resolve_global(entity, sys_con, command, resolved, resolving);
}

bool TransformSystem::resolve_global(
    ecs::entity entity,
    Accessor sys_con,
    ecs::Command &command,
    std::unordered_map<ecs::entity, bool> &resolved,
    std::unordered_set<ecs::entity> &resolving)
{
    if (auto it = resolved.find(entity); it != resolved.end())
        return it->second;

    if (!resolving.insert(entity).second) {
        // Cyclic parent chain: stop propagating instead of recursing forever.
        resolved[entity] = false;
        return false;
    }

    auto &local_opt = sys_con.get<ecs::Transform>(entity);
    if (!local_opt) {
        resolving.erase(entity);
        resolved[entity] = false;
        return false;
    }
    ecs::Transform &local = *local_opt;

    auto &global_opt = sys_con.get<ecs::GlobalTransform>(entity);
    ecs::GlobalTransform to_insert;
    ecs::GlobalTransform &global = global_opt ? *global_opt : to_insert;

    bool has_parent = static_cast<bool>(global._parent) && sys_con.is_entity_valid(global._parent.value());
    bool parent_has_transform = has_parent && sys_con.get<ecs::Transform>(*global._parent).has_value();
    bool parent_changed = parent_has_transform && resolve_global(*global._parent, sys_con, command, resolved, resolving);

    bool changed = local.is_dirty() || parent_changed;

    if (changed)
    {
        local.reset_dirty();

        if (!has_parent) {
            global.matrix = local.get_local_matrix();
        } else if (auto &parent_global = sys_con.get<ecs::GlobalTransform>(*global._parent)) {
            global.matrix = parent_global->matrix * local.get_local_matrix();
        } else {
            global.matrix = local.get_local_matrix();
        }
    }

    if (!global_opt) {
        command.add_component<ecs::GlobalTransform>(entity, to_insert);
    }

    resolving.erase(entity);
    resolved[entity] = changed;
    return changed;
}

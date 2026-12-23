#include "systems/TransformSystem.hpp"
#include "ecs/Command.hpp"
#include "components/Transform.hpp"
#include "components/GlobalTransform.hpp"
#include <algorithm>

void TransformSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    // Reused from last frame's capacity, just wiped back to Unvisited —
    // see the .hpp for why this beats two hash containers rebuilt every
    // frame.
    std::fill(_state.begin(), _state.end(), ResolveState::Unvisited);
    std::fill(_changed.begin(), _changed.end(), false);
    std::fill(_teleported.begin(), _teleported.end(), false);
    auto& globals = sys_con.components<ecs::GlobalTransform>();

    for (auto [entity, local] : sys_con.query<ecs::Transform>()) {
        // Most of a scene: on its own, and still.
        std::size_t const id = static_cast<std::size_t>(entity);
        if (id < _state.size() && _state[id] == ResolveState::Unvisited && !local.is_dirty())
            if (globals.contains(id) && !globals[id]->_parent) {
                _state[id] = ResolveState::Done;
                continue;
            }
        resolve_global(entity, sys_con, command);
    }
}

bool TransformSystem::resolve_global(ecs::entity entity, Accessor sys_con, ecs::Command &command)
{
    std::size_t const id = static_cast<std::size_t>(entity);
    if (id >= _state.size()) {
        _state.resize(id + 1, ResolveState::Unvisited);
        _changed.resize(id + 1, false);
        _teleported.resize(id + 1, false);
    }

    if (_state[id] == ResolveState::Done)
        return static_cast<bool>(_changed[id]);

    if (_state[id] == ResolveState::Resolving) {
        // Cyclic parent chain: stop propagating instead of recursing forever.
        _state[id] = ResolveState::Done;
        _changed[id] = false;
        return false;
    }
    _state[id] = ResolveState::Resolving;
    _teleported[id] = false;

    auto &local_opt = sys_con.get<ecs::Transform>(entity);
    if (!local_opt) {
        _state[id] = ResolveState::Done;
        _changed[id] = false;
        return false;
    }
    ecs::Transform &local = *local_opt;

    auto &global_opt = sys_con.get<ecs::GlobalTransform>(entity);
    ecs::GlobalTransform to_insert;
    ecs::GlobalTransform &global = global_opt ? *global_opt : to_insert;

    bool has_parent = static_cast<bool>(global._parent) && sys_con.is_entity_valid(global._parent.value());
    bool parent_has_transform = has_parent && sys_con.get<ecs::Transform>(*global._parent).has_value();
    // May grow _state/_changed further (the parent's id, or an ancestor's,
    // can be higher than entity's own) — every access below re-indexes by
    // `id` fresh rather than holding a reference across this call.
    bool parent_changed = parent_has_transform && resolve_global(*global._parent, sys_con, command);

    bool changed = local.is_dirty() || parent_changed;

    if (changed)
    {
        _teleported[id] = local.has_teleported()
            || (parent_has_transform && static_cast<bool>(_teleported[static_cast<std::size_t>(*global._parent)]));
        if (_teleported[id])
            global.previous_valid = false;
        local.reset_dirty();
        global.placed = true;

        if (!has_parent) {
            global.matrix = local.get_local_matrix();
        } else if (auto &parent_global = sys_con.get<ecs::GlobalTransform>(*global._parent)) {
            auto const& attached = sys_con.get<components3d::AttachToBone>(entity);
            global.matrix = attached ? parent_global->matrix * attached->socket * local.get_local_matrix()
                                     : parent_global->matrix * local.get_local_matrix();
        } else {
            global.matrix = local.get_local_matrix();
        }
    }

    if (!global_opt) {
        command.add_component<ecs::GlobalTransform>(entity, to_insert);
    }

    _state[id] = ResolveState::Done;
    _changed[id] = changed;
    return changed;
}

#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include <unordered_map>
#include <unordered_set>

class TransformSystem: public ecs::BaseSystem<ecs::Components<ecs::GlobalTransform, ecs::Transform>>
{
public:
    void execute(float deltatime, Accessor, ecs::Command &command) override;

private:
    // Resolves entity's GlobalTransform, recursively resolving its parent
    // first if needed. This guarantees parent-before-child ordering within
    // the frame regardless of entity creation/iteration order — a plain
    // single pass over the query can process a child before its parent and
    // leave the child's GlobalTransform a frame stale.
    // Returns true if entity's global matrix was (re)computed this frame.
    bool resolve_global(
        ecs::entity entity,
        Accessor sys_con,
        ecs::Command &command,
        std::unordered_map<ecs::entity, bool> &resolved,
        std::unordered_set<ecs::entity> &resolving);
};

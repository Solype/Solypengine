#pragma once

#include "animation/Pose.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include <cstdint>
#include <vector>

class TransformSystem: public ecs::BaseSystem<ecs::Components<ecs::RdComp<components3d::AttachToBone>, ecs::RWComp<ecs::GlobalTransform, ecs::Transform>>>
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
    bool resolve_global(ecs::entity entity, Accessor sys_con, ecs::Command &command);

    enum class ResolveState : std::uint8_t { Unvisited, Resolving, Done };

    // Per-frame memoization for resolve_global, indexed directly by
    // entity id instead of through a hash map/set — entity converts to a
    // plain small integer, and the registry recycles ids rather than
    // growing them unbounded, so direct indexing is both cheaper (no
    // hashing, no per-node heap allocation) and naturally bounded. Kept
    // as members so the backing storage is reused across frames: it only
    // ever grows (to cover the highest entity id resolve_global has ever
    // seen), and execute() just wipes it back to Unvisited each frame
    // instead of reallocating two hash containers from scratch.
    // _changed and _teleported (its own, or that of something above it) are
    // only meaningful where _state[id] == Done.
    std::vector<ResolveState> _state;
    std::vector<bool> _changed;
    std::vector<bool> _teleported;
};

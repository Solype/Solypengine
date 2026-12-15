#pragma once

#ifdef SOLYPENGINE_EDITOR_TOOLS

#include "ecs/Registry.hpp"
#include <glm/glm.hpp>
#include <optional>

// GlobalTransform's parents, as a tool changes them. Setup code or Update
// systems only, like everything taking a registry.
namespace ecs {

// Where `entity` is in the world, from its Transform and its parents' as
// they are now: GlobalTransform is only computed by the next tick.
glm::mat4 world_matrix(registry& reg, ecs::entity entity);

// Why `entity` can't have `parent` as its own; nullptr if it can.
char const *parent_refusal(registry& reg, entity const& entity, ecs::entity const& parent);

// Attaches it, or detaches it (nullopt). It stays where it is in the world:
// its Transform becomes relative to the new parent. (Turned under a parent
// stretched along one axis, it can't keep its exact shape.) false, nothing
// changed, without a Transform on both. Loops are the caller's to refuse.
bool set_parent(registry& reg, entity const& entity, std::optional<ecs::entity> const& parent);

}

#endif

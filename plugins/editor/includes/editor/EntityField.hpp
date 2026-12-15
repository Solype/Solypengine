#pragma once

#include "ecs/Registry.hpp"
#include <optional>

namespace editor {

// Fields pointing to another entity (ComponentDescription::select_entity),
// GlobalTransform's parent being one like the others.

// Why `entity`'s `field` can't point to `target`, for the user to read;
// nullptr if it can.
char const *target_problem(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info,
    ecs::FieldInfo const& field, ecs::entity target);

// Points it there, or to nothing, in the ecs::Scene too. false, nothing
// changed, if it can't.
bool point_to(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info, ecs::FieldInfo const& field,
    std::optional<ecs::entity> target);

// GlobalTransform's parent, for the Outliner's drag and drop.
struct EntityField {
    ecs::ComponentInfo const *info = nullptr;
    ecs::FieldInfo const *field = nullptr;
};
EntityField parent_field(ecs::registry& reg);

}

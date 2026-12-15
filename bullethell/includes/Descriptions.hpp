#pragma once

#include "ecs/Registry.hpp"

namespace bullethell {

// Lists the fields of the game's components, for the editor and the scene
// files (registry::describe_component). Called by on_init.
void describe_components(ecs::registry& reg);

}

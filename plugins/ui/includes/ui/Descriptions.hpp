#pragma once

#include "ecs/Registry.hpp"

namespace ui {

// Lists the fields of the plugin's components, for the editor and the scene
// files (registry::describe_component). Called by the plugin's on_init.
void describe_components(ecs::registry& reg);

}

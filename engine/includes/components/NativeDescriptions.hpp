#pragma once

#include "ecs/Registry.hpp"

// Lists the fields of the engine's own components
// (registry::describe_component), for tools like the editor.
void describe_native_components(ecs::registry& reg);

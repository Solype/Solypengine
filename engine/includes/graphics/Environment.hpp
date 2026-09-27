#pragma once

#include "graphics/Color.hpp"

namespace renderer {

// Scene-wide 3D look, read by the renderer every frame (a base resource,
// emplaced by Core; games tune it from on_init or any system).
struct Environment {
    // Distance fog: surfaces blend toward fog_color from fog_start to
    // fog_end (world units from the camera) — set it to the sky color
    // (WindowInfo::clear_color) to melt the horizon into it.
    bool fog = false;
    Color fog_color = Color::Black;
    float fog_start = 300.0f;
    float fog_end = 900.0f;

    // Real shadows from the first directional Light: a depth map rendered
    // from the light, covering `shadow_area` world units around what the
    // camera looks at (farther away, nothing is shadowed — hide it with
    // fog). Costs a second pass over every 3D object in that area.
    bool shadows = false;
    float shadow_area = 800.0f;

    // Blinn-Phong highlights: how strong, and how tight (higher = smaller,
    // sharper spots).
    float specular_strength = 0.25f;
    float shininess = 32.0f;
};

}

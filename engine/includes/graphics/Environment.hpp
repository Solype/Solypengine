#pragma once

#include "graphics/Color.hpp"
#include <string>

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

    // Light added up as light, not as colors, then brought back to the
    // screen the way film does: deeper shadows, highlights that don't burn.
    // `exposure`: how bright that comes out. For lights of about 1 to 4.
    bool filmic = false;
    float exposure = 1.0f;
    // The ambient light that comes from below, as a part of the one from
    // above: 1, the same from everywhere.
    Color ground_light = Color::White;

    // A sky behind the world, from fog_color at the horizon to this above,
    // with the first directional Light as its sun.
    bool sky = false;
    Color sky_color = Color::Blue;
    // Its clouds: darker at night.
    Color cloud_color = Color(0.93f, 0.95f, 0.98f);

    // On the screen's picture of the world (not render targets'): corners
    // and contacts darkened (0 to 1), as far as that many world units;
    // jagged edges smoothed; the corners of the picture darkened (0 to 1).
    float ambient_occlusion = 0.0f;
    float occlusion_radius = 60.0f;
    bool antialias = false;
    float vignette = 0.0f;
    // All of it in shades of `tint` (0 to 1), with grain (0 to 1): what a camera
    // sees at night.
    float monochrome = 0.0f;
    Color tint = Color::White;
    float grain = 0.0f;

    // Up close: the edges of the boxes worn round, each surface as smooth or as
    // rough as it is under the lights. For filmic light only.
    bool detailed = false;
    // A directory with photos of the surfaces, to use instead of the computed ones:
    // surfaces.txt has a line for each, "<name> <how wide, in world units> <how deep
    // its relief is>", its pictures are <name>.jpg (what the color is multiplied by,
    // halved) and <name>_relief.jpg (slope to the right, up, height). Names: those of
    // Surface, in lower case. Read once. Their relief shows with `detailed`.
    std::string surface_pictures;
    // How much what shines sends back of the LightGrid's light (0 to 1).
    float reflections = 0.0f;
    // What is nearly white glows around it (0 to 1).
    float bloom = 0.0f;
    // The dust of the air in the light of the first directional Light, with
    // `shadows` (0 to 1): its rays, behind a window. Over that many world units.
    float sun_rays = 0.0f;
    float sun_rays_reach = 1200.0f;
    Color sun_rays_color = Color::White;
    // How strong the colors are, and how far apart dark and light (to 2): 1, as
    // they are.
    float saturation = 1.0f;
    float contrast = 1.0f;

    // The screen's 3D drawn that much smaller (0.25 to 1), then brought to its size:
    // the 2D stays as sharp. With `render_fps`, that large at most, and as small as it
    // takes, down to half of it or 480 lines, for the graphics card to hold that many frames a
    // second (RenderScale.hpp). 0: always that size. WindowInfo::render_scale: the one now.
    float render_scale = 1.0f;
    float render_fps = 0.0f;
};

}

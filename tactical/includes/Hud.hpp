#pragma once

#include "ecs/Registry.hpp"
#include "graphics/RenderId.hpp"

namespace tactical {

// What is on the screen over the game, as in the tactical shooters everybody
// knows: the clock and who is still up at the top, health on the bottom left,
// the rifle and the charges on the bottom right, what was done on the top
// right. GameSystem gives it its values, HudSystem the rest.
void add_hud(ecs::registry& reg, renderer::AssetId font);
// The main menu, joining a game, the pause: hidden until MenuSystem says so.
void add_menus(ecs::registry& reg, renderer::AssetId font);

}

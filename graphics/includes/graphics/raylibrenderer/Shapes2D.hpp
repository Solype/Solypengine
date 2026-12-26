#pragma once

#include "components/components2d.hpp"
#include <raylib.h>

namespace renderer {

// A components2d::Rect with its RectStyle: shadow, fill, border, with smooth
// edges. Made of the quads raylib batches, without a shader: as cheap as a few
// dozen plain rectangles, and no draw call of its own.
// `size` on the screen, `scale` for the lengths of `style`, `opacity` for all
// its alphas, `rotation` in degrees around `center`.
void draw_styled_rect(Vector2 center, Vector2 size, float rotation, renderer::Color const& color,
    components2d::RectStyle const& style, float scale, float opacity);

}

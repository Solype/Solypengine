#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace renderer {

// Light worked out by the game rather than from the scene's Lights: a grid of
// cubes with, in each, the light of the air there. For many lamps that must not
// go through walls, which the Lights do: the game says where the light of each
// gets, and all of them cost as much as one. Added to the scene's Lights.
//
// A surface takes that of the air right in front of it, half a cell away: a wall
// as thin as a cell is lit on one side and dark on the other.
//
// (A base resource, emplaced by Core; a renderer that doesn't know of it draws
// without.)
struct LightGrid {
    // Each as the square root of what it is, 255 for `most`: finer in the dark.
    // `open`: 0 for what is solid, which counts for nothing, 255 for the air.
    // Anything between: something thinner than its cell. It counts for that much,
    // and stops the Lights that walls do (Light::stopped), but for what it is
    // itself: the back of a chair isn't in the shadow of its front.
    // From `kHalf` to `kHalf` + 3: a wall at 45 degrees through it, along z. Solid is
    // the half on the side of a corner, x + 2 * y of it (each 0 or 1) over `kHalf`; the
    // Lights go through the other half.
    static constexpr std::uint8_t kHalf = 2;
    struct Cell {
        std::uint8_t r = 0, g = 0, b = 0, open = 0;
    };

    // Where the first cell starts, and their side, in world units.
    glm::vec3 corner{ 0.0f };
    float cell = 1.0f;
    // How many along x, y and z. 0: no such light.
    glm::ivec3 size{ 0 };
    float most = 4.0f;
    // Its cells have the light of the sky too, as much as gets there: in the grid,
    // the ambient Lights add nothing. False: they do, everywhere.
    bool sky = false;
    // x first, then y, then z.
    std::vector<Cell> cells;
    // Another one each time something changed: the renderer only looks then.
    std::uint32_t revision = 0;

    bool empty() const { return cells.empty() || size.x <= 0 || size.y <= 0 || size.z <= 0; }
};

}

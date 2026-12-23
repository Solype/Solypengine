#pragma once

#include "Building.hpp"

// What the furniture and the walls look like: boxes a few centimeters thick
// over the blocks that stop people and bullets. Used by Plan.cpp.
namespace tactical {

enum class Piece {
    None, Desk, TwinDesk, Bookcase, Cabinet, Locker, Bench, Board, Rack, MeetingTable, Table, Counter,
    Fridge, Island, Sofa, LowTable, Stalls, Basins, Servers, Reception, Screen
};

// A doorway or a window (`bottom` over 0), in the cell of a wall.
struct Opening {
    bool along_x;
    int line, cell, bottom;
};

// A piece of `size` blocks, put at `corner`, turned by quarters.
void dress(std::vector<Detail>& details, Piece piece, glm::ivec2 size, glm::ivec2 corner, int turn);
// Skirting boards, frames around the openings, what hangs on the walls.
void dress_walls(std::vector<Detail>& details, Building const& building, std::vector<Opening> const& openings, std::uint32_t seed);

}

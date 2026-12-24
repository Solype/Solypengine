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
    bool barricaded = false;
};

// A piece of `size` blocks, put at `corner`, turned by quarters.
void dress(std::vector<Detail>& details, Piece piece, glm::ivec2 size, glm::ivec2 corner, int turn);
// Of a storey, heights being from its floor: skirting boards, panels, frames
// around the openings, what hangs on the walls.
void dress_walls(std::vector<Detail>& details, Building const& building, std::vector<Opening> const& openings, int storey, std::uint32_t seed);
// The floors and ceilings that a hole may go through: all but the ground and
// what is under the roof. Once every storey is there.
void dress_floors(std::vector<Detail>& details, Building const& building);
// What the floor of a room is covered with.
Look floor_look(RoomKind kind);
// The steps up from that storey, where they are.
void dress_stairs(std::vector<Detail>& details, Building::Stairs const& stairs, int storey);

}

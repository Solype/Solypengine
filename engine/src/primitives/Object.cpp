#include "public/primitives/Object.hpp"
#include "Globals.hpp"

bool Object::has_authority() const
{
    return this->authority == player_id;
}

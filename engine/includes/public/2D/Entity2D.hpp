#pragma once

#include <raylib.h>

#include "Entity.hpp"

namespace Engine2D
{
    class Entity2D : public Entity
    {
        protected:
            Vector2 location;
    };
}

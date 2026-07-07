#pragma once


#include <raylib.h>

#include "../Transform2D.hpp"

class Render2D : public Transform2D
{
public:
    virtual ~Render2D() = default;
    virtual void render() = 0;

private:
    size_t renderer_id;
};

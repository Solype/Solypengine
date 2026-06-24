#include <raylib.h>
#include <math.h>

Vector2 RotateVector(Vector2 v, float degrees)
{
    float r = degrees * DEG2RAD;

    float c = cosf(r);
    float s = sinf(r);

    return {
        v.x * c - v.y * s,
        v.x * s + v.y * c
    };
}

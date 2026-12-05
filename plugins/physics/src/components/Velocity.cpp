#include "components/Velocity.hpp"
#include <algorithm>

void physics::Velocity::set(glm::vec2 dir, float desired_speed)
{
    float len = glm::length(dir);
    _direction = len > 0.0001f ? dir / len : glm::vec2{0.0f, 0.0f};
    _speed = std::clamp(desired_speed, 0.0f, _max_speed);
}

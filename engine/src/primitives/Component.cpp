#include "public/primitives/Component.hpp"

void Component::begin_to_play()
{}

void Component::tick(float deltaTime)
{}

void Component::set_enabled(bool value)
{
    this->enabled = value;
}

bool Component::is_enabled(void) const
{
    return this->enabled;
}

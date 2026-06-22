#include "Actor.hpp"

void Actor::begin_to_play(void)
{
    for (auto &component : this->components) {
        component->begin_to_play();
    }
}

void Actor::tick(float deltatime)
{
    for (auto &component : this->components) {
        if (component->is_enabled()) {
            component->begin_to_play();
        }
    }
}

void Actor::tick(float deltaTime)
{}

void Actor::add_component(std::unique_ptr<Component> component)
{
    this->components.push_back(component);
}

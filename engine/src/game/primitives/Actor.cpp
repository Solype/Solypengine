#include "public/primitives/Actor.hpp"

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
            component->tick(deltatime);
        }
    }
}

void Actor::add_component(std::unique_ptr<Component> component)
{
    component->owner = this;
    this->components.push_back(std::move(component));
}

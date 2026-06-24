#include "SpaceComponent.hpp"

#include <algorithm>

SpaceComponent::SpaceComponent()
{
}

SpaceComponent* SpaceComponent::get_parent() const
{
    return parent;
}

const std::vector<SpaceComponent*>& SpaceComponent::get_children() const
{
    return children;
}

void SpaceComponent::attach_to(SpaceComponent* newParent)
{
    detach();

    parent = newParent;

    if (parent)
    {
        parent->children.push_back(this);
    }
}

void SpaceComponent::detach()
{
    if (!parent)
    {
        return;
    }

    auto& siblings = parent->children;

    siblings.erase(
        std::remove(
            siblings.begin(),
            siblings.end(),
            this
        ),
        siblings.end()
    );

    parent = nullptr;
}

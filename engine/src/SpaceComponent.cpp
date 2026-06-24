#include "SpaceComponent.hpp"

#include <algorithm>

SpaceComponent::SpaceComponent()
{
}

SpaceComponent* SpaceComponent::get_parent() const
{
    return parent;
}

const std::vector<SpaceComponent*>&
SpaceComponent::get_children() const
{
    return children;
}

void SpaceComponent::attach_to(
    SpaceComponent* newParent)
{
    detach();

    parent = newParent;

    if (parent) {
        parent->children.push_back(this);
    }

    mark_dirty();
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

    mark_dirty();
}

void SpaceComponent::mark_dirty()
{
    dirty = true;   
    for (auto child : children)
    {
        child->mark_dirty();
    }
}

#include "SpaceComponent.hpp"
#include <raymath.h>

Matrix SpaceComponent::get_local_matrix() const
{
    if (dirty) {
        localMatrix = build_local_matrix();
    }
    return localMatrix;
}

Matrix SpaceComponent::get_world_matrix() const
{
    if (!dirty) {
        return worldMatrix;
    }
    Matrix local = get_local_matrix();
    
    if (parent) {
        worldMatrix = MatrixMultiply( parent->get_world_matrix(), local );
    } else {
        worldMatrix = local;
    }
    dirty = false;
    return worldMatrix;
}

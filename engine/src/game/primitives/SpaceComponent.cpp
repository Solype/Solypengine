
#include <raymath.h>
#include <algorithm>
#include <cstdio>

#include "game/SpaceComponent.hpp"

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
    if (!parent) {
        return;
    }

    auto& siblings = parent->children;

    siblings.erase(
        std::remove(siblings.begin(),siblings.end(),this),
        siblings.end()
    );
    parent = nullptr;
    mark_dirty();
}

void SpaceComponent::mark_dirty()
{
    localDirty = true;
    worldDirty = true;

    for (auto* child : children)
    {
        child->mark_dirty();
    }
}

Matrix SpaceComponent::get_local_matrix() const
{
    if (localDirty) {
        localMatrix = build_local_matrix();
        localDirty = false;
    }
    return localMatrix;
}

Matrix SpaceComponent::get_world_matrix() const
{
    if (!worldDirty) {
        return worldMatrix;
    }

    Matrix local = get_local_matrix();

    if (parent) {
        worldMatrix = MatrixMultiply(
            local,
            parent->get_world_matrix()
        );
    } else {
        worldMatrix = local;
    }

    worldDirty = false;

    return worldMatrix;
}
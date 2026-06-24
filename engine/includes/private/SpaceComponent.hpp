#pragma once

#include <raymath.h>
#include <vector>

#include "public/primitives/Component.hpp"

class SpaceComponent : public Component
{
public:
    SpaceComponent();
    virtual ~SpaceComponent() = default;

    SpaceComponent* get_parent() const;
    const std::vector<SpaceComponent*>& get_children() const;

    void attach_to(SpaceComponent* parent);
    void detach();

    Matrix get_local_matrix() const;
    Matrix get_world_matrix() const;

protected:
    void mark_dirty();
    virtual Matrix build_local_matrix() const = 0;

private:
    mutable bool localDirty = true;
    mutable bool worldDirty = true;

    mutable Matrix localMatrix = MatrixIdentity();
    mutable Matrix worldMatrix = MatrixIdentity();


    SpaceComponent* parent = nullptr;
    std::vector<SpaceComponent*> children;
};

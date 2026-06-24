#pragma once

#include <memory>
#include <vector>

#include "Component.hpp"

class SpaceComponent : public Component
{
public:
    SpaceComponent();
    virtual ~SpaceComponent() = default;

    SpaceComponent* get_parent() const;

    void attach_to(SpaceComponent* parent);
    void detach();

    const std::vector<SpaceComponent*>& get_children() const;

protected:
    SpaceComponent* parent = nullptr;
    std::vector<SpaceComponent*> children;
};

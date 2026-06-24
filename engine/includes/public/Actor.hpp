#pragma once

#include <memory>
#include <vector>

#include "Object.hpp"
#include "Component.hpp"

class Actor : public Object
{
public:
    Actor() = default;
    virtual ~Actor() = default;


    void begin_to_play() override;
    void tick(float deltaTime) override;

    void add_component(std::unique_ptr<Component> &component);

    template<typename T>
    T* get_component() const;

protected:
    std::vector<std::unique_ptr<Component>> components;
};

#include "Actor.tpp"

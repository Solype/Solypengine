#pragma once

#include <vector>
#include <optional>
#include <algorithm>

#include "Entity.hpp"

namespace ecs
{

template<typename T>
class sparse_array
{
public:

    sparse_array() = default;
    ~sparse_array() = default;


    template<typename... Args>
    T& emplace_at(entity e, Args&&... args);


    void remove(entity e);
    bool contains(entity e) const;

    T& get(entity e);
    const T& get(entity e) const;

    const std::vector<entity>& entities() const;
    void clear();


private:

    std::vector<std::optional<T>> components;
    std::vector<entity> active_entities;
};

}
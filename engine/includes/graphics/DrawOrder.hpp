#pragma once

#include "components/components2d.hpp"
#include "ecs/Entity.hpp"
#include <algorithm>
#include <tuple>
#include <vector>

namespace renderer {

// One 2D component to draw. The kinds are in the order they are drawn in
// within a layer (components2d::Layer).
struct Drawn2D {
    enum class Kind { Sprite, Rect, Circle, Text };
    int layer;
    Kind kind;
    ecs::entity entity;
};

// Adds every entity with a `Component` but the hidden ones, in creation order. `sys`: the
// render system's accessor.
template<typename Component, typename Accessor>
void collect_2d(Accessor& sys, Drawn2D::Kind kind, std::vector<Drawn2D>& drawn)
{
    for (auto [entity, component] : sys.template query<Component>()) {
        if (auto& shown = sys.template get<components2d::Visibility>(entity); shown && !shown->visible)
            continue;
        auto& layer = sys.template get<components2d::Layer>(entity);
        drawn.push_back({ layer ? layer->order : 0, kind, entity });
    }
}

// What is drawn first, first.
inline void sort_2d(std::vector<Drawn2D>& drawn)
{
    std::ranges::stable_sort(drawn, {}, [](Drawn2D const& one) { return std::tuple(one.layer, one.kind); });
}

}

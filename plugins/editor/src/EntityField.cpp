#include "editor/EntityField.hpp"
#include "components/GlobalTransform.hpp"
#include "editor/Viewport.hpp"
#include "scene/Scene.hpp"
#include <variant>

namespace editor {

namespace {

// Whether following `field` from `start` leads to `entity`, or in circles.
bool leads_to(ecs::registry& reg, ecs::ComponentInfo const& info, ecs::FieldInfo const& field, ecs::entity start,
    ecs::entity entity)
{
    ecs::entity at = start;
    // No longer than there are entities: it goes in circles then.
    for (std::size_t steps = 0; steps <= reg.entity_id_limit(); ++steps) {
        if (at == entity)
            return true;
        void const *component = info.find(reg, at);
        if (!component)
            return false;
        auto const next = std::get<std::optional<ecs::entity>>(field.get(component));
        if (!next || !reg.is_entity_valid(*next))
            return false;
        at = *next;
    }
    return true;
}

}

char const *target_problem(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info,
    ecs::FieldInfo const& field, ecs::entity target)
{
    if (!reg.is_entity_valid(entity) || !reg.is_entity_valid(target))
        return "It's gone";
    if (!field.allow_recursion && leads_to(reg, info, field, target, entity))
        return "It would lead back to itself";
    if (field.refuse)
        if (char const *problem = field.refuse(reg, entity, target))
            return problem;
    if (auto scene = reg.resource<ecs::Scene>(); scene.is_valid() && scene->contains(reg, entity)
        && !scene->contains(reg, target))
        return "It isn't in the scene: this couldn't be saved";
    return nullptr;
}

bool point_to(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info, ecs::FieldInfo const& field,
    std::optional<ecs::entity> target)
{
    if (target && target_problem(reg, entity, info, field, *target))
        return false;
    if (field.assign) {
        if (!field.assign(reg, entity, target))
            return false;
    } else {
        void *component = info.find(reg, entity);
        if (!component || !field.set)
            return false;
        field.set(component, target);
    }
    if (auto scene = reg.resource<ecs::Scene>(); scene.is_valid())
        scene->record_field(reg, entity, info, field);
    wake_bodies(reg);
    return true;
}

EntityField parent_field(ecs::registry& reg)
{
    for (auto const *info : reg.component_infos())
        if (info->type == typeid(ecs::GlobalTransform))
            for (auto const& field : info->fields)
                if (field.name == "parent")
                    return { info, &field };
    return {};
}

}

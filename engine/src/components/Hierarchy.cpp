#ifdef SOLYPENGINE_EDITOR_TOOLS

#include "components/Hierarchy.hpp"
#include "animation/Pose.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include <cmath>

namespace ecs {

glm::mat4 world_matrix(registry& reg, ecs::entity entity)
{
    auto& transforms = reg.get_components<Transform>();
    auto& globals = reg.get_components<GlobalTransform>();

    glm::mat4 matrix(1.0f);
    // As deep as there are entities: no further, parents may loop.
    for (std::size_t depth = 0; depth <= reg.entity_id_limit(); ++depth) {
        if (!transforms.contains(entity)) {
            // Placed by something else than a Transform, or not at all.
            return globals.contains(entity) ? globals[entity]->matrix * matrix : matrix;
        }
        matrix = transforms[entity]->get_local_matrix() * matrix;
        auto const parent = globals.contains(entity) ? globals[entity]->_parent : std::nullopt;
        if (!parent || !reg.is_entity_valid(*parent) || !transforms.contains(*parent))
            return matrix;
        if (auto& attached = reg.get_components<components3d::AttachToBone>(); attached.contains(entity))
            matrix = attached[entity]->socket * matrix;
        entity = *parent;
    }
    return matrix;
}

char const *parent_refusal(registry& reg, entity const& entity, ecs::entity const& parent)
{
    auto& transforms = reg.get_components<Transform>();
    if (!transforms.contains(entity))
        return "It has no Transform";
    if (!transforms.contains(parent))
        return "The parent has no Transform";
    return nullptr;
}

bool set_parent(registry& reg, entity const& entity, std::optional<ecs::entity> const& parent)
{
    auto& transforms = reg.get_components<Transform>();
    if (!transforms.contains(entity) || (parent && parent_refusal(reg, entity, *parent)))
        return false;

    glm::mat4 const world = world_matrix(reg, entity);
    glm::mat4 const local = parent ? glm::inverse(world_matrix(reg, *parent)) * world : world;
    reg.emplace_component<GlobalTransform>(entity, GlobalTransform{ parent, world });

    Transform& transform = *transforms[entity];
    glm::vec3 scale{ glm::length(local[0]), glm::length(local[1]), glm::length(local[2]) };
    // Mirrored: a rotation can't say it, a scale can.
    if (glm::determinant(glm::mat3(local)) < 0.0f)
        scale.x = -scale.x;
    // A parent flattened to nothing: nowhere to put it back, left as it is.
    if (!std::isfinite(glm::dot(local[3], local[3])) || !std::isfinite(glm::dot(scale, scale)))
        return true;
    transform.set_local_position(glm::vec3(local[3]));
    if (glm::all(glm::greaterThan(glm::abs(scale), glm::vec3(1.0e-6f)))) {
        transform.set_local_rotation(glm::normalize(glm::quat_cast(glm::mat3(glm::vec3(local[0]) / scale.x,
            glm::vec3(local[1]) / scale.y, glm::vec3(local[2]) / scale.z))));
        transform.set_local_scale(scale);
    }
    return true;
}

}

#endif

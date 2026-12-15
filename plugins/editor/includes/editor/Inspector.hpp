#pragma once

#include "ecs/Registry.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <string>

namespace editor {

// The "Details" panel: the selected entity's components, their fields
// edited in place (registry::describe_component), and in the ecs::Scene
// when the entity is part of it.
class Inspector {
public:
    void draw(ecs::registry& reg, std::optional<ecs::entity>& selected);

private:
    void draw_component(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info,
        std::optional<ecs::entity>& selected);
    // Whether it was edited.
    bool draw_field(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info,
        ecs::FieldInfo const& field, void *component, std::optional<ecs::entity>& selected);
    // A field pointing to another entity: chosen from a list, or gone to.
    void select_entity(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info,
        ecs::FieldInfo const& field, std::optional<ecs::entity> current, std::optional<ecs::entity>& selected);
    void draw_add_component(ecs::registry& reg, ecs::entity entity);
    // Rotations are edited as angles.
    bool edit_rotation(char const *label, glm::quat& rotation);

    // The angles being edited, by widget: the same rotation has several
    // sets of angles, and reading them back from the quaternion would make
    // the others jump while one is dragged.
    unsigned int _angles_of = 0;
    glm::quat _angles_rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 _angles{ 0.0f };

    std::string _add_filter;
    std::string _entity_filter;
};

}

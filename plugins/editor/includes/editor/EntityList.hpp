#pragma once

#include "ecs/Command.hpp"
#include "ecs/Registry.hpp"
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace editor {

// What an entity is called: its ecs::Name, or else its most telling
// components ("Enemy, RigidBody3D").
std::string entity_label(ecs::registry& reg, ecs::entity entity);

// The "Outliner" panel: every alive entity, as a tree following
// GlobalTransform's parents, or flat while filtering. Dropped on another, a
// row is attached to it; below the rows, detached.
class EntityList {
public:
    // Changes `selected` on a click. Deletions go through `command`.
    void draw(ecs::registry& reg, ecs::Command& command, std::optional<ecs::entity>& selected);

private:
    struct Row {
        ecs::entity entity;
        int depth;
        bool has_children;
    };

    // Fills _children and _roots.
    void read_tree(ecs::registry& reg);
    void push_rows(ecs::entity entity, int depth);
    void push_filtered_rows(ecs::registry& reg);
    // Context menu: in and out of the ecs::Scene, if there is one.
    void draw_scene_items(ecs::registry& reg, ecs::entity entity);
    // Of the row just drawn (`row`), or of what is under them all (none).
    void drag_and_drop(ecs::registry& reg, std::optional<ecs::entity> row);
    void delete_with_children(ecs::entity entity, ecs::Command& command);

    struct Attach {
        ecs::entity entity;
        std::optional<ecs::entity> parent;
    };
    // Asked for while drawing the rows.
    std::optional<Attach> _attach;

    std::string _filter;
    std::unordered_set<std::size_t> _expanded;
    // What the last entity added to the scene has that can't be saved.
    std::string _left_out;

    // Rebuilt every frame, kept for their storage. _children is indexed by
    // entity id.
    std::vector<std::vector<ecs::entity>> _children;
    std::vector<ecs::entity> _roots;
    std::vector<Row> _rows;
};

}

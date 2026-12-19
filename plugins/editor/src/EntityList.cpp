#include "editor/EntityList.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Name.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "editor/EntityField.hpp"
#include "editor/OpenScenes.hpp"
#include <algorithm>
#include <cctype>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <utility>

namespace editor {

namespace {

bool contains_ignoring_case(std::string const& text, std::string const& part)
{
    auto const same = [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); };
    return std::search(text.begin(), text.end(), part.begin(), part.end(), same) != text.end();
}

// On nearly everything, so they say nothing about an entity.
bool is_telling(std::type_index type)
{
    return type != typeid(ecs::Transform) && type != typeid(ecs::GlobalTransform)
        && type != typeid(components2d::Visibility) && type != typeid(ecs::Name)
        && type != typeid(ecs::SceneObject);
}

// An entity that is its own ancestor, through GlobalTransform's parents.
bool in_parent_cycle(sparse_array<ecs::GlobalTransform>& globals, ecs::entity entity)
{
    ecs::entity ancestor = entity;
    for (std::size_t i = 0; i < globals.size(); ++i) {
        if (!globals.contains(ancestor) || !globals[ancestor]->_parent)
            return false;
        ancestor = *globals[ancestor]->_parent;
        if (ancestor == entity)
            return true;
    }
    return true;
}

}

std::string entity_label(ecs::registry& reg, ecs::entity entity)
{
    auto& names = reg.get_components<ecs::Name>();
    if (names.contains(entity) && !names[entity]->value.empty())
        return names[entity]->value;

    // The game's components are registered last, and say the most.
    constexpr int kShown = 2;
    std::string label;
    int shown = 0;
    auto const infos = reg.component_infos();
    for (auto info = infos.rbegin(); info != infos.rend() && shown < kShown; ++info) {
        if (!is_telling((*info)->type) || !(*info)->find(reg, entity))
            continue;
        if (shown++ > 0)
            label += ", ";
        label += (*info)->short_name();
    }
    return label.empty() ? "(empty)" : label;
}

void EntityList::read_tree(ecs::registry& reg)
{
    std::size_t const limit = reg.entity_id_limit();
    for (auto& children : _children)
        children.clear();
    if (_children.size() < limit)
        _children.resize(limit);
    _roots.clear();

    auto& globals = reg.get_components<ecs::GlobalTransform>();
    for (std::size_t id = 0; id < limit; ++id) {
        ecs::entity const entity = reg.entity_from_index(id);
        if (!reg.is_entity_valid(entity))
            continue;
        auto const parent = globals.contains(id) ? globals[id]->_parent : std::nullopt;
        if (parent && reg.is_entity_valid(*parent) && !in_parent_cycle(globals, entity))
            _children[*parent].push_back(entity);
        else
            _roots.push_back(entity);
    }
}

void EntityList::push_rows(ecs::entity entity, int depth)
{
    bool const has_children = !_children[entity].empty();
    _rows.push_back({ entity, depth, has_children });
    if (has_children && _expanded.contains(entity))
        for (ecs::entity const child : _children[entity])
            push_rows(child, depth + 1);
}

void EntityList::push_filtered_rows(ecs::registry& reg)
{
    for (std::size_t id = 0; id < reg.entity_id_limit(); ++id) {
        ecs::entity const entity = reg.entity_from_index(id);
        if (!reg.is_entity_valid(entity))
            continue;
        // Any of its components, not only the ones its label shows.
        bool matches = contains_ignoring_case("#" + std::to_string(id), _filter)
            || contains_ignoring_case(entity_label(reg, entity), _filter);
        if (!matches)
            for (auto const *info : reg.component_infos())
                if (contains_ignoring_case(info->short_name(), _filter) && info->find(reg, entity)) {
                    matches = true;
                    break;
                }
        if (matches)
            _rows.push_back({ entity, 0, false });
    }
}

void EntityList::draw_scene_items(ecs::registry& reg, ecs::entity entity)
{
    if (ecs::Scene *scene = scene_of(reg, entity)) {
        if (ImGui::MenuItem("Remove from the scene"))
            scene->remove(reg, entity);
        ImGui::SetItemTooltip("With its children. They stay until the game reloads");
        return;
    }
    auto& globals = reg.get_components<ecs::GlobalTransform>();
    auto const parent = globals.contains(entity) ? globals[entity]->_parent : std::nullopt;
    // Its parent's, as it can't be saved in another one.
    bool const attached = parent && reg.is_entity_valid(*parent);
    ecs::Scene *scene = attached ? scene_of(reg, *parent) : active_scene(reg);
    if (!scene && !attached)
        return;
    bool const orphan = !scene;
    if (ImGui::MenuItem("Add to the scene", nullptr, false, !orphan)) {
        _left_out.clear();
        for (std::string const& name : scene->add(reg, entity))
            _left_out += (_left_out.empty() ? "" : ", ") + name;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", orphan ? "Its parent isn't in the scene" : "As it is now, to be saved with it");
}

void EntityList::drag_and_drop(ecs::registry& reg, std::optional<ecs::entity> row)
{
    constexpr char const *kPayload = "entity";
    if (row && ImGui::BeginDragDropSource()) {
        auto const id = static_cast<std::size_t>(*row);
        ImGui::SetDragDropPayload(kPayload, &id, sizeof(id));
        ImGui::Text("#%zu  %s", id, entity_label(reg, *row).c_str());
        ImGui::EndDragDropSource();
    }
    if (!ImGui::BeginDragDropTarget())
        return;
    if (ImGuiPayload const *dragged = ImGui::GetDragDropPayload(); dragged && dragged->IsDataType(kPayload)) {
        ecs::entity const entity = reg.entity_from_index(*static_cast<std::size_t const *>(dragged->Data));
        auto const [info, parent] = parent_field(reg);
        if (char const *problem = info && row ? target_problem(reg, entity, *info, *parent, *row) : nullptr)
            ImGui::SetTooltip("%s", problem);
        else if (ImGui::AcceptDragDropPayload(kPayload))
            _attach = Attach{ entity, row };
    }
    ImGui::EndDragDropTarget();
}

void EntityList::delete_with_children(ecs::entity entity, ecs::Command& command)
{
    for (ecs::entity const child : _children[entity])
        delete_with_children(child, command);
    command.delete_entity(entity);
}

void EntityList::draw(ecs::registry& reg, ecs::Command& command, std::optional<ecs::entity>& selected)
{
    if (!ImGui::Begin("Outliner")) {
        ImGui::End();
        return;
    }

    if (ImGui::Button("New")) {
        selected = reg.create_entity(ecs::Transform{});
        if (ecs::Scene *scene = active_scene(reg))
            scene->add(reg, *selected);
    }
    ImGui::SetItemTooltip("Create an entity with a Transform, in the scene if there is one");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##filter", "Filter: name, component, #id", &_filter);

    if (!_left_out.empty()) {
        ImGui::TextColored({ 1.0f, 0.7f, 0.3f, 1.0f }, "Won't be saved: %s", _left_out.c_str());
        if (ImGui::SmallButton("OK"))
            _left_out.clear();
    }

    bool const has_scene = active_scene(reg);
    auto& in_scene = reg.get_components<ecs::SceneObject>();
    read_tree(reg);
    _rows.clear();
    if (_filter.empty()) {
        for (ecs::entity const root : _roots)
            push_rows(root, 0);
    } else {
        push_filtered_rows(reg);
    }

    std::optional<ecs::entity> to_delete;
    if (ImGui::BeginChild("rows")) {
        // Only the rows on screen are drawn (and labelled).
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(_rows.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                Row const& row = _rows[static_cast<std::size_t>(i)];
                bool const open = _expanded.contains(row.entity);
                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow
                    | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_NoTreePushOnOpen;
                if (!row.has_children)
                    flags |= ImGuiTreeNodeFlags_Leaf;
                if (selected == row.entity)
                    flags |= ImGuiTreeNodeFlags_Selected;

                float const indent = static_cast<float>(row.depth) * ImGui::GetStyle().IndentSpacing;
                if (indent > 0.0f)
                    ImGui::Indent(indent);
                ImGui::PushID(static_cast<int>(static_cast<std::size_t>(row.entity)));
                if (row.has_children)
                    ImGui::SetNextItemOpen(open);
                // What isn't part of the scene is dimmed, when there is one.
                bool const dimmed = has_scene && !in_scene.contains(row.entity);
                if (dimmed)
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                ImGui::TreeNodeEx("##row", flags, "#%zu  %s", static_cast<std::size_t>(row.entity),
                    entity_label(reg, row.entity).c_str());
                if (dimmed)
                    ImGui::PopStyleColor();
                if (ImGui::IsItemToggledOpen()) {
                    if (open)
                        _expanded.erase(row.entity);
                    else
                        _expanded.insert(row.entity);
                } else if (ImGui::IsItemClicked()) {
                    selected = row.entity;
                }
                drag_and_drop(reg, row.entity);
                if (ImGui::BeginPopupContextItem()) {
                    selected = row.entity;
                    auto& globals = reg.get_components<ecs::GlobalTransform>();
                    bool const attached = globals.contains(row.entity) && globals[row.entity]->_parent;
                    if (ImGui::MenuItem("Detach from its parent", nullptr, false, attached))
                        _attach = Attach{ row.entity, std::nullopt };
                    draw_scene_items(reg, row.entity);
                    if (ImGui::MenuItem("Delete", "Del"))
                        to_delete = row.entity;
                    ImGui::SetItemTooltip("With its children");
                    ImGui::EndPopup();
                }
                ImGui::PopID();
                if (indent > 0.0f)
                    ImGui::Unindent(indent);
            }
        }
        // What is left under the rows: dropped there, out of its parent.
        ImGui::Dummy({ std::max(ImGui::GetContentRegionAvail().x, 1.0f),
            std::max(ImGui::GetContentRegionAvail().y, ImGui::GetTextLineHeight()) });
        drag_and_drop(reg, std::nullopt);
    }
    ImGui::EndChild();

    if (auto const attach = std::exchange(_attach, std::nullopt))
        if (auto const [info, parent] = parent_field(reg); info
            && point_to(reg, attach->entity, *info, *parent, attach->parent) && attach->parent)
            _expanded.insert(*attach->parent);

    if (selected && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::GetIO().WantTextInput
        && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
        to_delete = selected;
    if (to_delete && reg.is_entity_valid(*to_delete)) {
        if (ecs::Scene *scene = scene_of(reg, *to_delete))
            scene->remove(reg, *to_delete);
        // Created just above: it has no place in _children yet, nor children.
        if (*to_delete < _children.size())
            delete_with_children(*to_delete, command);
        _expanded.erase(*to_delete);
        selected.reset();
    }
    ImGui::End();
}

}

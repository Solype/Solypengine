#include "editor/EntityList.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Name.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include <algorithm>
#include <cctype>
#include <imgui.h>
#include <imgui_stdlib.h>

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
        && type != typeid(components2d::Visibility) && type != typeid(ecs::Name);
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
        ecs::entity const entity(id);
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
        ecs::entity const entity(id);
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

void EntityList::delete_with_children(ecs::entity entity, ecs::Command& command)
{
    for (ecs::entity const child : _children[entity])
        delete_with_children(child, command);
    command.delete_entity(entity);
}

void EntityList::draw(ecs::registry& reg, ecs::Command& command, std::optional<ecs::entity>& selected)
{
    if (!ImGui::Begin("Entities")) {
        ImGui::End();
        return;
    }

    if (ImGui::Button("New")) {
        selected = reg.create_entity(ecs::Transform{});
    }
    ImGui::SetItemTooltip("Create an entity with a Transform");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##filter", "Filter: name, component, #id", &_filter);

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
                ImGui::TreeNodeEx("##row", flags, "#%zu  %s", static_cast<std::size_t>(row.entity),
                    entity_label(reg, row.entity).c_str());
                if (ImGui::IsItemToggledOpen()) {
                    if (open)
                        _expanded.erase(row.entity);
                    else
                        _expanded.insert(row.entity);
                } else if (ImGui::IsItemClicked()) {
                    selected = row.entity;
                }
                if (ImGui::BeginPopupContextItem()) {
                    selected = row.entity;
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
    }
    ImGui::EndChild();

    if (selected && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::GetIO().WantTextInput
        && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
        to_delete = selected;
    if (to_delete && reg.is_entity_valid(*to_delete)) {
        // Created just above: it has no place in _children yet, nor children.
        if (*to_delete < _children.size())
            delete_with_children(*to_delete, command);
        _expanded.erase(*to_delete);
        selected.reset();
    }
    ImGui::End();
}

}

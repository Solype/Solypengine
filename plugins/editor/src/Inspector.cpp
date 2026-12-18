#include "editor/Inspector.hpp"
#include "components/Name.hpp"
#include "editor/EntityList.hpp"
#include "editor/EntityField.hpp"
#include "editor/Viewport.hpp"
#include "graphics/AssetStore.hpp"
#include "scene/Scene.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace editor {

namespace {

constexpr float kDefaultStep = 0.1f;

std::string asset_label(renderer::AssetId id, assets::AssetVariant const& asset)
{
    std::string const what = std::visit([](auto const& a) -> std::string {
        using T = std::decay_t<decltype(a)>;
        if constexpr (std::is_same_v<T, assets::ShaderAsset>)
            return a.get_fragment_path().empty() ? a.get_vertex_path() : a.get_fragment_path();
        else if constexpr (std::is_same_v<T, assets::RenderTargetAsset>)
            return "target: " + a.get_name();
        else
            return a.get_path();
    }, asset);
    return "#" + std::to_string(id.value()) + "  " + what;
}

// The assets of the same kind as the current one, or all of them when
// there is none: a field doesn't say which kind it takes.
bool edit_asset(ecs::registry& reg, char const *label, renderer::AssetId& id)
{
    auto store = reg.resource<assets::AssetStore>();
    if (!store.is_valid())
        return false;

    auto const& all = store->get_all();
    auto const current = all.find(id);
    std::string const preview = current != all.end() ? asset_label(id, current->second)
        : id.value() == 0 ? "(none)" : "#" + std::to_string(id.value()) + "  (unknown)";

    bool edited = false;
    if (ImGui::BeginCombo(label, preview.c_str())) {
        if (ImGui::Selectable("(none)", id.value() == 0)) {
            id = renderer::AssetId{ 0 };
            edited = true;
        }
        std::vector<std::pair<std::size_t, std::string>> choices;
        for (auto const& [asset_id, asset] : all)
            if (current == all.end() || asset.index() == current->second.index())
                choices.emplace_back(asset_id.value(), asset_label(asset_id, asset));
        std::sort(choices.begin(), choices.end());
        for (auto const& [value, name] : choices) {
            if (ImGui::Selectable(name.c_str(), value == id.value())) {
                id = renderer::AssetId{ value };
                edited = true;
            }
        }
        ImGui::EndCombo();
    }
    return edited;
}

// Edits are kept in the scene too, if the entity is part of it: that's
// what gets saved (see ecs::Scene).
template<typename Record>
void record(ecs::registry& reg, Record const& what)
{
    if (auto scene = reg.resource<ecs::Scene>(); scene.is_valid())
        what(*scene.operator->().operator->());
}

bool same_rotation(glm::quat const& a, glm::quat const& b)
{
    return std::abs(glm::dot(a, b)) > 0.999999f;
}

}

bool Inspector::edit_rotation(char const *label, glm::quat& rotation)
{
    unsigned int const widget = ImGui::GetID(label);
    glm::vec3 angles = widget == _angles_of && same_rotation(rotation, _angles_rotation)
        ? _angles : glm::degrees(glm::eulerAngles(rotation));

    if (!ImGui::DragFloat3(label, glm::value_ptr(angles), 0.5f, 0.0f, 0.0f, "%.1f"))
        return false;
    rotation = glm::normalize(glm::quat(glm::radians(angles)));
    _angles_of = widget;
    _angles_rotation = rotation;
    _angles = angles;
    return true;
}

void Inspector::select_entity(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info,
    ecs::FieldInfo const& field, std::optional<ecs::entity> current, std::optional<ecs::entity>& selected)
{
    auto const label = [&](ecs::entity e) {
        return "#" + std::to_string(static_cast<std::size_t>(e)) + "  " + entity_label(reg, e);
    };
    if (current && !reg.is_entity_valid(*current))
        current.reset();

    float const spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    float const go_width = ImGui::CalcTextSize("Go").x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SetNextItemWidth(current ? -(go_width + spacing) : -1.0f);
    // Read-only, it can still be followed.
    ImGui::BeginDisabled(!field.set);
    if (ImGui::BeginCombo("##v", current ? label(*current).c_str() : "(none)", ImGuiComboFlags_HeightLarge)) {
        if (ImGui::IsWindowAppearing()) {
            _entity_filter.clear();
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##filter", "Filter", &_entity_filter);
        ImGuiTextFilter const filter(_entity_filter.c_str());

        std::optional<std::optional<ecs::entity>> chosen;
        if (ImGui::Selectable("(none)", !current))
            chosen.emplace(std::nullopt);
        for (std::size_t id = 0; id < reg.entity_id_limit(); ++id) {
            ecs::entity const candidate = reg.entity_from_index(id);
            if (target_problem(reg, entity, info, field, candidate))
                continue;
            std::string const text = label(candidate);
            if (filter.PassFilter(text.c_str()) && ImGui::Selectable(text.c_str(), current == candidate))
                chosen.emplace(candidate);
        }
        if (chosen)
            point_to(reg, entity, info, field, *chosen);
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (current) {
        ImGui::SameLine(0.0f, spacing);
        if (ImGui::Button("Go"))
            selected = *current;
        ImGui::SetItemTooltip("Select it");
    }
}

bool Inspector::draw_field(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info,
    ecs::FieldInfo const& field, void *component, std::optional<ecs::entity>& selected)
{
    ecs::FieldValue value = field.get(component);
    float const step = field.step > 0.0f ? field.step : kDefaultStep;
    bool const bounded = field.min > std::numeric_limits<float>::lowest() || field.max < std::numeric_limits<float>::max();
    float const *low = bounded ? &field.min : nullptr;
    float const *high = bounded ? &field.max : nullptr;

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(field.name.c_str());
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::PushID(field.name.c_str());

    bool const read_only = !field.set;
    if (read_only && !field.is_entity)
        ImGui::BeginDisabled();

    bool const edited = std::visit([&](auto& v) -> bool {
        using T = std::decay_t<decltype(v)>;
        constexpr ImGuiSliderFlags kClamp = ImGuiSliderFlags_AlwaysClamp;

        if constexpr (std::is_same_v<T, bool>) {
            return ImGui::Checkbox("##v", &v);
        } else if constexpr (std::is_same_v<T, std::int64_t>) {
            if (!field.labels.empty()) {
                bool const known = v >= 0 && v < static_cast<std::int64_t>(field.labels.size());
                bool changed = false;
                if (ImGui::BeginCombo("##v", known ? field.labels[static_cast<std::size_t>(v)].c_str() : "?")) {
                    for (std::size_t i = 0; i < field.labels.size(); ++i) {
                        if (ImGui::Selectable(field.labels[i].c_str(), static_cast<std::int64_t>(i) == v)) {
                            v = static_cast<std::int64_t>(i);
                            changed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                return changed;
            }
            if (field.is_mask)
                return ImGui::InputScalar("##v", ImGuiDataType_S64, &v, nullptr, nullptr, "%08llX",
                    ImGuiInputTextFlags_CharsHexadecimal);
            std::int64_t const min = bounded ? static_cast<std::int64_t>(field.min) : 0;
            std::int64_t const max = bounded ? static_cast<std::int64_t>(field.max) : 0;
            return ImGui::DragScalar("##v", ImGuiDataType_S64, &v, 0.1f, bounded ? &min : nullptr,
                bounded ? &max : nullptr, "%lld", bounded ? kClamp : ImGuiSliderFlags_None);
        } else if constexpr (std::is_same_v<T, float>) {
            return ImGui::DragScalar("##v", ImGuiDataType_Float, &v, step, low, high, "%.3f",
                bounded ? kClamp : ImGuiSliderFlags_None);
        } else if constexpr (std::is_same_v<T, glm::vec2> || std::is_same_v<T, glm::vec3> || std::is_same_v<T, glm::vec4>) {
            return ImGui::DragScalarN("##v", ImGuiDataType_Float, glm::value_ptr(v), T::length(), step, low, high,
                "%.2f", bounded ? kClamp : ImGuiSliderFlags_None);
        } else if constexpr (std::is_same_v<T, glm::quat>) {
            return edit_rotation("##v", v);
        } else if constexpr (std::is_same_v<T, renderer::Color>) {
            glm::vec4 rgba = v.value();
            if (!ImGui::ColorEdit4("##v", glm::value_ptr(rgba), ImGuiColorEditFlags_AlphaPreviewHalf))
                return false;
            v = renderer::Color(rgba.r, rgba.g, rgba.b, rgba.a);
            return true;
        } else if constexpr (std::is_same_v<T, std::string>) {
            return ImGui::InputTextMultiline("##v", &v, { -1.0f, ImGui::GetTextLineHeight() * 2.5f });
        } else if constexpr (std::is_same_v<T, renderer::AssetId>) {
            return edit_asset(reg, "##v", v);
        } else {
            static_assert(std::is_same_v<T, std::optional<ecs::entity>>);
            // Does it all itself: it can take more than this component.
            select_entity(reg, entity, info, field, v, selected);
            return false;
        }
    }, value);

    if (read_only && !field.is_entity)
        ImGui::EndDisabled();
    if (edited && !read_only)
        field.set(component, value);
    ImGui::PopID();
    return edited && !read_only;
}

void Inspector::draw_component(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info,
    std::optional<ecs::entity>& selected)
{
    void *component = info.find(reg, entity);
    if (!component)
        return;

    ImGui::PushID(info.name.c_str());
    bool keep = true;
    bool const open = ImGui::CollapsingHeader(info.short_name().c_str(), &keep, ImGuiTreeNodeFlags_DefaultOpen);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", info.name.c_str());
    if (open) {
        if (!info.described) {
            ImGui::TextDisabled("Not described (registry::describe_component)");
        } else if (!info.fields.empty() && ImGui::BeginTable("fields", 2, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.38f);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.62f);
            for (auto const& field : info.fields)
                if (draw_field(reg, entity, info, field, component, selected)) {
                    record(reg, [&](ecs::Scene& scene) { scene.record_field(reg, entity, info, field); });
                    if (info.name == "ecs::Transform" || info.name == "physics::Collider3D")
                        wake_bodies(reg);
                }
            ImGui::EndTable();
        }
    }
    ImGui::PopID();
    if (!keep) {
        info.remove(reg, entity);
        record(reg, [&](ecs::Scene& scene) { scene.forget_component(reg, entity, info); });
    }
}

void Inspector::draw_add_component(ecs::registry& reg, ecs::entity entity)
{
    if (ImGui::Button("Add component", { -1.0f, 0.0f })) {
        _add_filter.clear();
        ImGui::OpenPopup("add");
    }
    if (!ImGui::BeginPopup("add"))
        return;

    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##filter", "Filter", &_add_filter);
    ImGuiTextFilter const filter(_add_filter.c_str());
    if (ImGui::BeginChild("types", { 260.0f, 300.0f })) {
        for (auto const *info : reg.component_infos()) {
            if (!info->add || info->find(reg, entity) || !filter.PassFilter(info->name.c_str()))
                continue;
            if (ImGui::Selectable(info->name.c_str())) {
                info->add(reg, entity);
                record(reg, [&](ecs::Scene& scene) { scene.record_component(reg, entity, *info); });
                ImGui::CloseCurrentPopup();
            }
        }
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

void Inspector::draw(ecs::registry& reg, std::optional<ecs::entity>& selected)
{
    if (!ImGui::Begin("Details")) {
        ImGui::End();
        return;
    }
    if (!selected) {
        ImGui::TextDisabled("Select an entity");
        ImGui::End();
        return;
    }

    // Following a parent changes `selected`: from the next frame on.
    ecs::entity const entity = *selected;
    // Widgets keep their state by entity, not across them.
    ImGui::PushID(static_cast<int>(static_cast<std::size_t>(entity)));

    ImGui::AlignTextToFramePadding();
    ImGui::Text("#%zu", static_cast<std::size_t>(entity));
    ImGui::SameLine();
    auto& names = reg.get_components<ecs::Name>();
    std::string name = names.contains(entity) ? names[entity]->value : std::string{};
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##name", entity_label(reg, entity).c_str(), &name)) {
        if (name.empty())
            reg.remove_component<ecs::Name>(entity);
        else
            reg.emplace_component<ecs::Name>(entity, ecs::Name{ name });
        record(reg, [&](ecs::Scene& scene) { scene.record_name(reg, entity); });
    }
    record(reg, [&](ecs::Scene& scene) {
        if (!scene.contains(reg, entity))
            ImGui::TextDisabled("Not in the scene: edits aren't saved");
    });
    ImGui::Separator();

    for (auto const *info : reg.component_infos())
        // The name is just above, and the link to the scene isn't to be
        // touched.
        if (info->type != typeid(ecs::Name) && info->type != typeid(ecs::SceneObject))
            draw_component(reg, entity, *info, selected);

    ImGui::Spacing();
    draw_add_component(reg, entity);
    ImGui::PopID();
    ImGui::End();
}

}

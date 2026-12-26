#include "editor/Viewport.hpp"
#include "components/AudioSource.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Hierarchy.hpp"
#include "components/MusicSource.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "editor/EntityList.hpp"
#include "graphics/Picking.hpp"
#include "graphics/SceneOccluders.hpp"
#include "graphics/TextMetrics.hpp"
#include "graphics/components3d.hpp"
#include "editor/OpenScenes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>
#include <ImGuizmo.h>
#include <limits>
#include <utility>

namespace editor {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kIconRadius = 9.0f;

constexpr ImU32 kSelectedColor = IM_COL32(255, 170, 40, 255);
constexpr ImU32 kColliderColor = IM_COL32(90, 230, 120, 110);

template<typename T>
bool has(ecs::registry& reg, ecs::entity entity)
{
    return reg.get_components<T>().contains(entity);
}

// Lines of the world on ImGui's picture, cut where they pass behind the
// eye. Points are in gameplay space.
class WorldLines {
public:
    WorldLines(ImDrawList& list, renderer::CameraView const& view) : _list(list), _view(view) {}

    void line(glm::vec3 a, glm::vec3 b, ImU32 color, float thickness = 1.0f) const
    {
        glm::vec3 const eye = _view.eye_position();
        glm::vec3 const forward = renderer::swap_yz(_view.forward);
        // A little past the near plane, for world_to_screen to take it.
        float const near_plane = _view.near_plane * 1.01f;
        float const depth_a = glm::dot(a - eye, forward) - near_plane;
        float const depth_b = glm::dot(b - eye, forward) - near_plane;
        if (depth_a < 0.0f && depth_b < 0.0f)
            return;
        if (depth_a < 0.0f)
            a = glm::mix(a, b, depth_a / (depth_a - depth_b));
        else if (depth_b < 0.0f)
            b = glm::mix(b, a, depth_b / (depth_b - depth_a));
        auto const from = _view.world_to_screen(a);
        auto const to = _view.world_to_screen(b);
        if (from && to)
            _list.AddLine({ from->position.x, from->position.y }, { to->position.x, to->position.y }, color, thickness);
    }

    // The box [-0.5, 0.5]^3 placed by `matrix`.
    void box(glm::mat4 const& matrix, ImU32 color, float thickness = 1.0f) const
    {
        std::array<glm::vec3, 8> corners;
        for (int i = 0; i < 8; ++i)
            corners[static_cast<std::size_t>(i)] = glm::vec3(matrix
                * glm::vec4((i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f, 1.0f));
        for (std::size_t i = 0; i < 8; ++i)
            for (std::size_t axis = 1; axis <= 4; axis *= 2)
                if (!(i & axis))
                    line(corners[i], corners[i | axis], color, thickness);
    }

    // `u` and `v`: two radii at right angles.
    void circle(glm::vec3 center, glm::vec3 u, glm::vec3 v, ImU32 color, float thickness = 1.0f) const
    {
        constexpr int kSegments = 32;
        glm::vec3 previous = center + u;
        for (int i = 1; i <= kSegments; ++i) {
            float const angle = 2.0f * kPi * static_cast<float>(i) / kSegments;
            glm::vec3 const next = center + u * std::cos(angle) + v * std::sin(angle);
            line(previous, next, color, thickness);
            previous = next;
        }
    }

    void sphere(glm::vec3 center, float radius, ImU32 color, float thickness = 1.0f) const
    {
        glm::vec3 const x{ radius, 0.0f, 0.0f };
        glm::vec3 const y{ 0.0f, radius, 0.0f };
        glm::vec3 const z{ 0.0f, 0.0f, radius };
        circle(center, x, y, color, thickness);
        circle(center, x, z, color, thickness);
        circle(center, y, z, color, thickness);
    }

    // Along the z of `placed`, `half_height` from its middle to its tips.
    void capsule(glm::mat4 const& placed, float radius, float half_height, ImU32 color, float thickness = 1.0f) const
    {
        glm::vec3 const center(placed[3]);
        glm::vec3 const up(placed[2]);
        float const segment = std::max(half_height - radius, 0.0f);
        glm::vec3 const x = glm::vec3(placed[0]) * radius;
        glm::vec3 const y = glm::vec3(placed[1]) * radius;
        for (float const side : { 1.0f, -1.0f }) {
            glm::vec3 const end = center + up * (segment * side);
            circle(end, x, y, color, thickness);
            arc(end, x, up * (radius * side), color, thickness);
            arc(end, y, up * (radius * side), color, thickness);
        }
        for (glm::vec3 const& side : { x, -x, y, -y })
            line(center + side + up * segment, center + side - up * segment, color, thickness);
    }

private:
    // Half a circle, from `u` to `-u` through `v`.
    void arc(glm::vec3 center, glm::vec3 u, glm::vec3 v, ImU32 color, float thickness) const
    {
        constexpr int kSegments = 16;
        glm::vec3 previous = center + u;
        for (int i = 1; i <= kSegments; ++i) {
            float const angle = kPi * static_cast<float>(i) / kSegments;
            glm::vec3 const next = center + u * std::cos(angle) + v * std::sin(angle);
            line(previous, next, color, thickness);
            previous = next;
        }
    }

    ImDrawList& _list;
    renderer::CameraView const& _view;
};

// Render space <-> gameplay space, for a matrix: y and z swapped on both
// sides. A rotation stays a rotation.
glm::mat4 swap_axes(glm::mat4 const& m)
{
    glm::mat4 swapped;
    auto const swap = [](glm::vec4 v) { return glm::vec4(v.x, v.z, v.y, v.w); };
    swapped[0] = swap(m[0]);
    swapped[1] = swap(m[2]);
    swapped[2] = swap(m[1]);
    swapped[3] = swap(m[3]);
    return swapped;
}

// Render-space points (what the renderers' shared matrices give) to
// gameplay ones.
glm::mat4 to_gameplay(glm::mat4 const& render_matrix)
{
    glm::mat4 m = render_matrix;
    for (int i = 0; i < 4; ++i)
        std::swap(m[i].y, m[i].z);
    return m;
}

// Its position is in pixels, on the screen or on a canvas: nowhere in the
// world.
bool is_flat(ecs::registry& reg, ecs::entity entity)
{
    if (has<components2d::CanvasTarget>(reg, entity) || has<components2d::Camera2D>(reg, entity))
        return true;
    return !has<components2d::WorldAnchor>(reg, entity)
        && (has<components2d::Sprite>(reg, entity) || has<components2d::Rect>(reg, entity)
            || has<components2d::Circle>(reg, entity) || has<components2d::Text>(reg, entity));
}

ecs::ComponentInfo const *find_info(ecs::registry& reg, std::string const& name)
{
    for (auto const *info : reg.component_infos())
        if (info->name == name)
            return info;
    return nullptr;
}

ecs::FieldInfo const *find_field(ecs::ComponentInfo const& info, std::string const& name)
{
    auto const found = std::ranges::find(info.fields, name, &ecs::FieldInfo::name);
    return found == info.fields.end() ? nullptr : &*found;
}

// Takes a field's value as the starting one too, if the entity is in a scene.
void record(ecs::registry& reg, ecs::entity entity, ecs::ComponentInfo const& info, ecs::FieldInfo const& field)
{
    if (ecs::Scene *scene = scene_of(reg, entity))
        scene->record_field(reg, entity, info, field);
}

// On the screen, not on a canvas shown in the world.
bool is_on_screen(ecs::registry& reg, ecs::entity entity)
{
    if (has<components2d::CanvasTarget>(reg, entity))
        return false;
    ecs::ComponentInfo const *box = find_info(reg, "ui::Box");
    return (box && box->find(reg, entity))
        || (is_flat(reg, entity) && !has<components2d::Camera2D>(reg, entity));
}

bool has_3d_look(ecs::registry& reg, ecs::entity entity)
{
    return has<components3d::Cuboid>(reg, entity) || has<components3d::Sphere3D>(reg, entity)
        || has<components3d::Plane>(reg, entity) || has<components3d::MeshRenderer>(reg, entity)
        || has<components3d::Billboard>(reg, entity) || has<components3d::Text3D>(reg, entity);
}

bool is_hidden(ecs::registry& reg, ecs::entity entity)
{
    auto& visibilities = reg.get_components<components2d::Visibility>();
    return visibilities.contains(entity) && !visibilities[entity]->visible;
}

glm::vec3 unit_or(glm::vec3 v, glm::vec3 otherwise)
{
    return glm::length(v) > 1.0e-6f ? glm::normalize(v) : otherwise;
}

// Two directions at right angles to `axis`, and to each other.
std::pair<glm::vec3, glm::vec3> across(glm::vec3 axis)
{
    glm::vec3 const other = std::abs(axis.z) < 0.9f ? glm::vec3{ 0.0f, 0.0f, 1.0f } : glm::vec3{ 1.0f, 0.0f, 0.0f };
    glm::vec3 const u = glm::normalize(glm::cross(axis, other));
    return { u, glm::cross(axis, u) };
}

// The outline of what an entity looks like, or would if it weren't hidden.
// Gameplay space; `radius` around `center`, to frame it.
struct Shape {
    std::vector<glm::mat4> boxes;
    glm::vec3 center{ 0.0f };
    float radius = 10.0f;
};

Shape shape_of(ecs::registry& reg, ecs::entity entity)
{
    Shape shape;
    auto& globals = reg.get_components<ecs::GlobalTransform>();
    if (!globals.contains(entity))
        return shape;
    ecs::GlobalTransform const& global = *globals[entity];
    shape.center = global.get_position();

    if (auto& cuboids = reg.get_components<components3d::Cuboid>(); cuboids.contains(entity))
        shape.boxes.push_back(to_gameplay(renderer::cuboid_render_matrix(global, *cuboids[entity])));
    if (auto& spheres = reg.get_components<components3d::Sphere3D>(); spheres.contains(entity)) {
        glm::vec3 const center = renderer::swap_yz(renderer::sphere_render_center(*spheres[entity], global));
        float const size = renderer::sphere_render_radius(*spheres[entity], global) * 2.0f;
        shape.boxes.push_back(glm::scale(glm::translate(glm::mat4(1.0f), center), glm::vec3(size)));
    }
    // A model's size is the renderer's to know: what it last drew.
    if (has<components3d::MeshRenderer>(reg, entity))
        if (auto occluders = reg.resource<renderer::SceneOccluders>(); occluders.is_valid())
            for (auto const& box : occluders->boxes)
                if (box.entity == static_cast<std::size_t>(entity))
                    shape.boxes.push_back(to_gameplay(glm::inverse(box.to_local)));

    if (!shape.boxes.empty()) {
        glm::mat4 const& box = shape.boxes.front();
        shape.center = glm::vec3(box[3]);
        shape.radius = 0.5f * glm::length(glm::vec3(glm::length(box[0]), glm::length(box[1]), glm::length(box[2])));
    }
    return shape;
}

// physics::Collider3D through its description: the editor runs with or
// without the physics plugin.
struct Collider {
    enum class Shape : std::int64_t { Box, Sphere, Plane, Capsule, Mesh };
    Shape shape = Shape::Box;
    glm::vec3 half_extents{ 0.0f };
    float radius = 0.0f;
    float half_height = 0.0f;
    glm::vec3 offset{ 0.0f };
};

std::optional<Collider> read_collider(ecs::ComponentInfo const& info, void const *component)
{
    Collider collider;
    int found = 0;
    for (auto const& field : info.fields) {
        ecs::FieldValue const value = field.get(component);
        if (auto const *shape = std::get_if<std::int64_t>(&value); shape && field.name == "shape")
            collider.shape = static_cast<Collider::Shape>(*shape), ++found;
        else if (auto const *extents = std::get_if<glm::vec3>(&value); extents && field.name == "half_extents")
            collider.half_extents = *extents, ++found;
        else if (auto const *radius = std::get_if<float>(&value); radius && field.name == "radius")
            collider.radius = *radius, ++found;
        else if (auto const *half_height = std::get_if<float>(&value); half_height && field.name == "half_height")
            collider.half_height = *half_height, ++found;
        else if (auto const *offset = std::get_if<glm::vec3>(&value); offset && field.name == "offset")
            collider.offset = *offset, ++found;
    }
    return found == 5 ? std::optional(collider) : std::nullopt;
}

// A button that stays lit while `on`.
bool toggle(char const *label, bool on)
{
    if (on)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    bool const clicked = ImGui::SmallButton(label);
    if (on)
        ImGui::PopStyleColor();
    return clicked;
}

}

void wake_bodies(ecs::registry& reg)
{
    ecs::ComponentInfo const *info = find_info(reg, "physics::RigidBody3D");
    if (!info)
        return;
    auto const asleep = std::find_if(info->fields.begin(), info->fields.end(),
        [](ecs::FieldInfo const& field) { return field.name == "asleep"; });
    if (asleep == info->fields.end() || !asleep->set)
        return;
    for (std::size_t const id : reg.get_components<ecs::Transform>().used_indices())
        if (void *body = info->find(reg, reg.entity_from_index(id)))
            asleep->set(body, false);
}

void Viewport::enter(ecs::registry& reg)
{
    _looking = false;
    _panning = false;
    auto view = reg.resource<renderer::CameraView>();
    // A game in 2D has nothing to fly around in: it's shown as it is.
    _available = view.is_valid() && view->active;
    if (_available && !_placed) {
        _camera.match(*view.operator->().operator->());
        _placed = true;
    }
}

void Viewport::control_camera(ecs::registry& reg, renderer::UiOverlay const& overlay,
    std::optional<ecs::entity> selected, float dt)
{
    ImGuiIO const& io = ImGui::GetIO();
    auto const& input = overlay.input;

    // Starting over the world only; then until the button is released,
    // wherever the mouse goes.
    if (!io.WantCaptureMouse && !ImGuizmo::IsUsing()) {
        _looking = _looking || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
        _panning = _panning || ImGui::IsMouseClicked(ImGuiMouseButton_Middle);
    }
    _looking = _looking && ImGui::IsMouseDown(ImGuiMouseButton_Right);
    _panning = _panning && ImGui::IsMouseDown(ImGuiMouseButton_Middle);

    if (_looking) {
        _camera.look(input.cursor_delta);
        if (input.wheel != 0.0f)
            _speed = std::clamp(_speed * std::pow(1.2f, input.wheel), 10.0f, 5000.0f);
        auto const axis = [](ImGuiKey positive, ImGuiKey negative) {
            return (ImGui::IsKeyDown(positive) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(negative) ? 1.0f : 0.0f);
        };
        float const reach = _speed * (io.KeyShift ? 3.0f : 1.0f) * std::min(dt, 0.1f);
        _camera.move(axis(ImGuiKey_D, ImGuiKey_A) * reach, axis(ImGuiKey_W, ImGuiKey_S) * reach,
            axis(ImGuiKey_E, ImGuiKey_Q) * reach);
        return;
    }
    if (_panning) {
        renderer::CameraView const view = _camera.view(1.0f, 1.0f);
        _camera.pan(input.cursor_delta, overlay.display_size.y, glm::length(view.target - view.eye));
    } else if (!io.WantCaptureMouse && input.wheel != 0.0f) {
        _camera.move(0.0f, input.wheel * _speed * 0.15f, 0.0f);
    }

    if (io.WantTextInput || io.KeyCtrl)
        return;
    if (ImGui::IsKeyPressed(ImGuiKey_W, false))
        _tool = Tool::Move;
    if (ImGui::IsKeyPressed(ImGuiKey_E, false))
        _tool = Tool::Turn;
    if (ImGui::IsKeyPressed(ImGuiKey_R, false))
        _tool = Tool::Scale;
    if (selected && ImGui::IsKeyPressed(ImGuiKey_F, false) && has<ecs::GlobalTransform>(reg, *selected)
        && !is_flat(reg, *selected)) {
        Shape const shape = shape_of(reg, *selected);
        _camera.focus(shape.center, shape.radius);
    }
}

void Viewport::find_markers(ecs::registry& reg)
{
    _markers.clear();
    if (!_show_hidden)
        return;

    auto& globals = reg.get_components<ecs::GlobalTransform>();
    auto& lights = reg.get_components<components3d::Light>();
    auto& cameras = reg.get_components<components3d::Camera>();
    for (std::size_t const id : globals.used_indices()) {
        ecs::entity const entity = reg.entity_from_index(id);
        if (!globals.contains(id) || is_flat(reg, entity))
            continue;

        Marker marker{ entity, Marker::Kind::Empty, globals[id]->get_position(), {}, 0.0f, { 0.8f, 0.85f, 0.95f, 1.0f } };
        if (lights.contains(id)) {
            marker.kind = Marker::Kind::Light;
            marker.color = glm::vec4(glm::vec3(lights[id]->color.value()), 1.0f);
        } else if (cameras.contains(id)) {
            marker.kind = Marker::Kind::Camera;
            // At the eye, which may be far behind the entity.
            marker.position = renderer::camera_view(*cameras[id], *globals[id], 16.0f, 9.0f).eye_position();
            marker.color = { 0.5f, 0.8f, 1.0f, 1.0f };
        } else if (has_3d_look(reg, entity)) {
            if (!is_hidden(reg, entity))
                continue;
            marker.kind = Marker::Kind::Hidden;
            marker.color = { 1.0f, 0.55f, 0.55f, 1.0f };
        } else if (has<audio::AudioSource>(reg, entity) || has<audio::MusicSource>(reg, entity)) {
            marker.kind = Marker::Kind::Sound;
            marker.color = { 0.8f, 0.6f, 1.0f, 1.0f };
        }

        auto const point = _view.world_to_screen(marker.position);
        if (!point)
            continue;
        marker.on_screen = point->position;
        marker.depth = point->depth;
        _markers.push_back(marker);
    }
    // Farthest first: the nearest is drawn over the others.
    std::sort(_markers.begin(), _markers.end(), [](Marker const& a, Marker const& b) { return a.depth > b.depth; });
}

void Viewport::draw_markers(ImDrawList& list, std::optional<ecs::entity> selected) const
{
    for (Marker const& marker : _markers) {
        ImVec2 const at{ marker.on_screen.x, marker.on_screen.y };
        bool const is_selected = selected == marker.entity;
        float const alpha = is_selected ? 1.0f : std::clamp(1.2f - marker.depth / 3000.0f, 0.35f, 1.0f);
        ImU32 const color = ImGui::ColorConvertFloat4ToU32({ marker.color.r, marker.color.g, marker.color.b, alpha });
        constexpr float r = kIconRadius;

        list.AddCircleFilled(at, r + 3.0f, IM_COL32(15, 18, 25, static_cast<int>(170.0f * alpha)));
        list.AddCircle(at, r + 3.0f, is_selected ? kSelectedColor : color, 0, is_selected ? 2.5f : 1.0f);
        switch (marker.kind) {
            case Marker::Kind::Light:
                list.AddCircleFilled(at, r * 0.42f, color);
                for (int i = 0; i < 8; ++i) {
                    float const angle = kPi * static_cast<float>(i) / 4.0f;
                    ImVec2 const way{ std::cos(angle), std::sin(angle) };
                    list.AddLine({ at.x + way.x * r * 0.62f, at.y + way.y * r * 0.62f },
                        { at.x + way.x * r * 0.95f, at.y + way.y * r * 0.95f }, color, 1.5f);
                }
                break;
            case Marker::Kind::Camera:
                list.AddRectFilled({ at.x - r * 0.8f, at.y - r * 0.45f }, { at.x + r * 0.25f, at.y + r * 0.45f }, color, 1.5f);
                list.AddTriangleFilled({ at.x + r * 0.3f, at.y }, { at.x + r * 0.85f, at.y - r * 0.45f },
                    { at.x + r * 0.85f, at.y + r * 0.45f }, color);
                break;
            case Marker::Kind::Sound:
                list.AddTriangleFilled({ at.x - r * 0.7f, at.y }, { at.x, at.y - r * 0.7f }, { at.x, at.y + r * 0.7f }, color);
                list.PathArcTo(at, r * 0.6f, -0.9f, 0.9f);
                list.PathStroke(color, 0, 1.5f);
                break;
            case Marker::Kind::Hidden:
                list.AddRect({ at.x - r * 0.55f, at.y - r * 0.55f }, { at.x + r * 0.55f, at.y + r * 0.55f }, color, 0.0f, 0, 1.5f);
                list.AddLine({ at.x - r * 0.8f, at.y + r * 0.8f }, { at.x + r * 0.8f, at.y - r * 0.8f }, color, 1.5f);
                break;
            case Marker::Kind::Empty:
                list.AddLine({ at.x - r * 0.6f, at.y }, { at.x + r * 0.6f, at.y }, color, 1.5f);
                list.AddLine({ at.x, at.y - r * 0.6f }, { at.x, at.y + r * 0.6f }, color, 1.5f);
                break;
        }
    }
}

void Viewport::draw_colliders(ecs::registry& reg, ImDrawList& list, std::optional<ecs::entity> selected) const
{
    ecs::ComponentInfo const *info = find_info(reg, "physics::Collider3D");
    if (!info)
        return;
    WorldLines const lines(list, _view);
    auto& transforms = reg.get_components<ecs::Transform>();
    for (std::size_t const id : transforms.used_indices()) {
        bool const is_selected = selected == reg.entity_from_index(id);
        if (!transforms.contains(id) || (!_show_colliders && !is_selected))
            continue;
        void const *component = info->find(reg, reg.entity_from_index(id));
        auto const collider = component ? read_collider(*info, component) : std::nullopt;
        if (!collider || collider->shape == Collider::Shape::Plane)
            continue;

        // As the physics places it: without the scale.
        glm::mat4 const world = world_matrix(reg, reg.entity_from_index(id));
        glm::mat4 turned(1.0f);
        for (int axis = 0; axis < 3; ++axis)
            turned[axis] = glm::vec4(unit_or(glm::vec3(world[axis]), glm::vec3(turned[axis])), 0.0f);
        turned[3] = world[3];
        glm::mat4 const placed = glm::translate(turned, collider->offset);
        ImU32 const color = is_selected ? IM_COL32(90, 230, 120, 255) : kColliderColor;
        if (collider->shape == Collider::Shape::Sphere)
            lines.sphere(glm::vec3(placed[3]), collider->radius, color);
        else if (collider->shape == Collider::Shape::Capsule)
            lines.capsule(placed, collider->radius, collider->half_height, color);
        else
            lines.box(glm::scale(placed, collider->half_extents * 2.0f), color);
    }
}

void Viewport::draw_selection(ecs::registry& reg, ImDrawList& list, ecs::entity selected) const
{
    auto& globals = reg.get_components<ecs::GlobalTransform>();
    if (!globals.contains(selected) || is_flat(reg, selected))
        return;
    ecs::GlobalTransform const& global = *globals[selected];
    glm::vec3 const position = global.get_position();
    WorldLines const lines(list, _view);

    for (glm::mat4 const& box : shape_of(reg, selected).boxes)
        lines.box(box, kSelectedColor, 2.0f);
    if (auto& billboards = reg.get_components<components3d::Billboard>(); billboards.contains(selected)) {
        renderer::Panel const panel = renderer::billboard_panel(*billboards[selected], global, _view);
        glm::vec3 const corner = renderer::swap_yz(panel.top_left);
        glm::vec3 const along = renderer::swap_yz(panel.across);
        glm::vec3 const down = renderer::swap_yz(panel.down);
        lines.line(corner, corner + along, kSelectedColor, 2.0f);
        lines.line(corner + along, corner + along + down, kSelectedColor, 2.0f);
        lines.line(corner + along + down, corner + down, kSelectedColor, 2.0f);
        lines.line(corner + down, corner, kSelectedColor, 2.0f);
    }

    // How far a light reaches, and where it points.
    if (auto& lights = reg.get_components<components3d::Light>(); lights.contains(selected)) {
        components3d::Light const& light = *lights[selected];
        constexpr ImU32 kReach = IM_COL32(255, 225, 120, 170);
        glm::vec3 const direction = unit_or(glm::mat3(global.matrix) * light.direction, { 0.0f, 0.0f, -1.0f });
        auto const [u, v] = across(direction);
        switch (light.type) {
            case components3d::Light::Type::Ambient:
                break;
            case components3d::Light::Type::Directional:
                for (glm::vec3 const side : { glm::vec3{ 0.0f }, u * 12.0f, -u * 12.0f, v * 12.0f, -v * 12.0f })
                    lines.line(position + side, position + side + direction * 60.0f, kReach, 1.5f);
                break;
            case components3d::Light::Type::Point:
                lines.sphere(position, light.range, kReach);
                break;
            case components3d::Light::Type::Spot: {
                float const angle = glm::radians(std::clamp(light.outer_angle, 0.0f, 89.0f));
                glm::vec3 const end = position + direction * (light.range * std::cos(angle));
                float const radius = light.range * std::sin(angle);
                lines.circle(end, u * radius, v * radius, kReach);
                for (glm::vec3 const side : { u, -u, v, -v })
                    lines.line(position, end + side * radius, kReach);
                break;
            }
        }
    }

    // What a camera sees, cut short.
    if (auto& cameras = reg.get_components<components3d::Camera>(); cameras.contains(selected)) {
        constexpr ImU32 kSight = IM_COL32(130, 205, 255, 200);
        renderer::CameraView const seen = renderer::camera_view(*cameras[selected], global, 16.0f, 9.0f);
        glm::vec3 const eye = seen.eye_position();
        float const length = std::min(seen.far_plane, 80.0f);
        std::array<glm::vec3, 4> corners;
        std::array<glm::vec2, 4> const pixels{ { { 0.0f, 0.0f }, { 16.0f, 0.0f }, { 16.0f, 9.0f }, { 0.0f, 9.0f } } };
        for (std::size_t i = 0; i < 4; ++i)
            corners[i] = eye + seen.screen_to_direction(pixels[i]) * length;
        for (std::size_t i = 0; i < 4; ++i) {
            lines.line(eye, corners[i], kSight);
            lines.line(corners[i], corners[(i + 1) % 4], kSight);
        }
        lines.line(eye, position, IM_COL32(130, 205, 255, 90));
    }
}

bool Viewport::draw_gizmo(ecs::registry& reg, ImDrawList& list, ecs::entity selected)
{
    auto& transforms = reg.get_components<ecs::Transform>();
    if (!transforms.contains(selected) || is_flat(reg, selected))
        return false;

    ImGuizmo::OPERATION const operation = _tool == Tool::Move ? ImGuizmo::TRANSLATE
        : _tool == Tool::Turn ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
    // Scaling along the world's axes would skew what is turned.
    ImGuizmo::MODE const mode = _local_axes || _tool == Tool::Scale ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
    float const step = _tool == Tool::Move ? 10.0f : _tool == Tool::Turn ? 15.0f : 0.1f;
    std::array<float, 3> const steps{ step, step, step };

    glm::mat4 const view = glm::lookAtRH(_view.eye, _view.eye + _view.forward, _view.up);
    glm::mat4 const projection = glm::perspectiveRH_NO(glm::radians(_view.fov), _view.width / _view.height,
        _view.near_plane, _view.far_plane);
    glm::mat4 const before = world_matrix(reg, selected);
    glm::mat4 matrix = swap_axes(before);

    ImGuizmo::SetDrawlist(&list);
    ImGuizmo::SetRect(0.0f, 0.0f, _view.width, _view.height);
    ImGuizmo::PushID(static_cast<int>(static_cast<std::size_t>(selected)));
    // Not while flying: the cursor is nowhere then.
    ImGuizmo::Enable(!_looking && !_panning);
    bool const moved = ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(projection), operation, mode,
        glm::value_ptr(matrix), nullptr, ImGui::GetIO().KeyCtrl ? steps.data() : nullptr);

    if (moved) {
        // Back under its parent. Only what the tool is for changes: the
        // rest would drift from being taken apart every frame.
        ecs::Transform& transform = *transforms[selected];
        glm::mat4 const parent = before * glm::inverse(transform.get_local_matrix());
        glm::mat4 const local = glm::inverse(parent) * swap_axes(matrix);
        glm::vec3 const scale{ glm::length(local[0]), glm::length(local[1]), glm::length(local[2]) };
        char const *field = "position";
        bool const valid = std::isfinite(glm::dot(local[3], local[3])) && glm::all(glm::greaterThan(scale, glm::vec3(1.0e-4f)));
        if (valid && _tool == Tool::Move) {
            transform.set_local_position(glm::vec3(local[3]));
        } else if (valid && _tool == Tool::Turn) {
            field = "rotation";
            transform.set_local_rotation(glm::normalize(glm::quat_cast(glm::mat3(glm::vec3(local[0]) / scale.x,
                glm::vec3(local[1]) / scale.y, glm::vec3(local[2]) / scale.z))));
        } else if (valid) {
            field = "scale";
            transform.set_local_scale(scale);
        }
        if (valid)
            wake_bodies(reg);
        if (ecs::Scene *scene = scene_of(reg, selected); valid && scene)
            if (auto const *info = find_info(reg, "ecs::Transform"))
                for (auto const& described : info->fields)
                    if (described.name == field)
                        scene->record_field(reg, selected, *info, described);
    }
    bool const has_mouse = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    ImGuizmo::PopID();
    return has_mouse;
}

std::optional<ecs::entity> Viewport::pick(ecs::registry& reg, glm::vec2 cursor) const
{
    // Icons first, they're drawn over everything: the nearest one, last.
    for (auto marker = _markers.rbegin(); marker != _markers.rend(); ++marker)
        if (glm::length(marker->on_screen - cursor) <= kIconRadius + 3.0f)
            return marker->entity;

    glm::vec3 const eye = _view.eye_position();
    glm::vec3 const direction = _view.screen_to_direction(cursor);
    std::optional<ecs::entity> found;
    float nearest = _view.far_plane;
    if (auto occluders = reg.resource<renderer::SceneOccluders>(); occluders.is_valid()) {
        if (auto const hit = occluders->raycast(eye, direction, nearest); hit && reg.is_entity_valid(reg.entity_from_index(hit->entity))) {
            found = reg.entity_from_index(hit->entity);
            nearest = hit->distance;
        }
    }
    auto& billboards = reg.get_components<components3d::Billboard>();
    auto& globals = reg.get_components<ecs::GlobalTransform>();
    for (std::size_t const id : billboards.used_indices()) {
        if (!billboards.contains(id) || !globals.contains(id) || is_hidden(reg, reg.entity_from_index(id)))
            continue;
        auto const hit = renderer::raycast_panel(renderer::billboard_panel(*billboards[id], *globals[id], _view), eye, direction);
        if (hit && hit->distance < nearest) {
            found = reg.entity_from_index(id);
            nearest = hit->distance;
        }
    }
    return found;
}

void Viewport::draw_toolbar(ecs::registry& reg, std::optional<ecs::entity>& selected)
{
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
        | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing
        | ImGuiWindowFlags_NoMove;
    if (ImGui::Begin("##viewport", nullptr, kFlags)) {
        if (toggle("Move", _tool == Tool::Move))
            _tool = Tool::Move;
        ImGui::SetItemTooltip("W (Z on AZERTY). Ctrl held: by steps of 10");
        ImGui::SameLine();
        if (toggle("Turn", _tool == Tool::Turn))
            _tool = Tool::Turn;
        ImGui::SetItemTooltip("E. Ctrl held: by steps of 15 degrees");
        ImGui::SameLine();
        if (toggle("Scale", _tool == Tool::Scale))
            _tool = Tool::Scale;
        ImGui::SetItemTooltip("R. Colliders don't follow: change their size in Details");
        ImGui::SameLine();
        if (ImGui::SmallButton(_local_axes ? "Own axes" : "World axes"))
            _local_axes = !_local_axes;
        ImGui::SetItemTooltip("Move and turn along the selection's own axes, or the world's. Scale: always its own");
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (toggle("Icons", _show_hidden))
            _show_hidden = !_show_hidden;
        ImGui::SetItemTooltip("Lights, cameras, sounds, hidden and empty entities");
        ImGui::SameLine();
        if (toggle("Colliders", _show_colliders))
            _show_colliders = !_show_colliders;
        ImGui::SameLine();
        if (toggle("HUD", _show_hud))
            _show_hud = !_show_hud;
        ImGui::SetItemTooltip("The game's 2D: menus, HUD. Click an element to select it (again: the one below),\npull it to move it, Ctrl held: by steps of 10");
        ImGui::SameLine();
        if (toggle("Fog", _show_fog))
            _show_fog = !_show_fog;
        ImGui::SameLine();
        ImGui::TextDisabled("| speed %.0f", static_cast<double>(_speed));
        ImGui::SetItemTooltip("Right button held: look, fly (WASD, ZQSD on AZERTY), wheel: speed\n"
                              "Middle button: pan. Wheel: forward. F: go to the selection");

        // The sun is nowhere: no place in the world for an icon.
        if (_show_hidden) {
            bool first = true;
            for (std::size_t const id : reg.get_components<components3d::Light>().used_indices()) {
                ecs::entity const entity = reg.entity_from_index(id);
                if (!has<components3d::Light>(reg, entity) || has<ecs::GlobalTransform>(reg, entity))
                    continue;
                if (first)
                    ImGui::TextDisabled("Placed nowhere:");
                first = false;
                ImGui::SameLine();
                ImGui::PushID(static_cast<int>(id));
                if (toggle(entity_label(reg, entity).c_str(), selected == entity))
                    selected = entity;
                ImGui::PopID();
            }
        }
    }
    ImGui::End();
}

void Viewport::find_flats(ecs::registry& reg, renderer::UiOverlay& overlay, std::optional<ecs::entity> selected, glm::vec4 room)
{
    // Another scene, or one just selected: shown if that's what there is to
    // edit. Then it's up to the toolbar's button.
    scenes::Scenes const *scenes = open_scenes(reg);
    if (scenes && _scenes_seen != scenes->changes()) {
        _scenes_seen = scenes->changes();
        _show_hud = false;
        auto& objects = reg.get_components<ecs::SceneObject>();
        for (std::size_t const id : objects.used_indices())
            _show_hud = _show_hud || is_on_screen(reg, reg.entity_from_index(id));
    }
    if (selected && selected != _last_selected && is_on_screen(reg, *selected))
        _show_hud = true;
    _last_selected = selected;

    // The whole screen, in what is left under the toolbar.
    constexpr float kToolbar = 44.0f;
    constexpr float kMargin = 8.0f;
    glm::vec2 const game = glm::max(overlay.display_size, glm::vec2(1.0f));
    glm::vec2 const free = glm::max(glm::vec2(room.z - 2.0f * kMargin, room.w - kToolbar - kMargin), glm::vec2(64.0f, 36.0f));
    _screen_zoom = std::min({ free.x / game.x, free.y / game.y, 1.0f });
    glm::vec2 const size = game * _screen_zoom;
    glm::vec2 const at = glm::round(glm::vec2(room.x + kMargin, room.y + kToolbar) + (free - size) * 0.5f);
    _screen = { at, size };
    overlay.hide_2d = !_show_hud;
    overlay.frame_2d = _screen;

    _flats.clear();
    if (!_show_hud)
        return;
    ecs::ComponentInfo const *box_info = find_info(reg, "ui::Box");
    ecs::FieldInfo const *box_position = box_info ? find_field(*box_info, "rect_position") : nullptr;
    ecs::FieldInfo const *box_size = box_info ? find_field(*box_info, "rect_size") : nullptr;
    auto& layers = reg.get_components<components2d::Layer>();
    auto& globals = reg.get_components<ecs::GlobalTransform>();
    for (std::size_t const id : globals.used_indices()) {
        ecs::entity const entity = reg.entity_from_index(id);
        if (!globals.contains(id) || !is_on_screen(reg, entity) || (is_hidden(reg, entity) && selected != entity))
            continue;
        Flat flat{ entity, globals[id]->get_position(), { 0.0f, 0.0f }, layers.contains(id) ? layers[id]->order : 0 };
        glm::vec2 const scale = globals[id]->get_scale();
        if (void const *box = box_position && box_size ? box_info->find(reg, entity) : nullptr) {
            flat.position = std::get<glm::vec2>(box_position->get(box));
            flat.size = std::get<glm::vec2>(box_size->get(box));
        } else if (auto& rects = reg.get_components<components2d::Rect>(); rects.contains(id)) {
            flat.size = rects[id]->size * scale;
            flat.position -= flat.size * 0.5f;
        } else if (auto& circles = reg.get_components<components2d::Circle>(); circles.contains(id)) {
            flat.size = glm::vec2(circles[id]->radius * (scale.x + scale.y));
            flat.position -= flat.size * 0.5f;
        } else if (auto& texts = reg.get_components<components2d::Text>(); texts.contains(id)) {
            auto const metrics = reg.resource<renderer::TextMetrics>();
            flat.size = (metrics.is_valid() ? metrics->measure(*texts[id]) : renderer::estimate_text(*texts[id])) * scale;
            flat.position.x -= texts[id]->align == components2d::Text::Align::Left ? 0.0f
                : texts[id]->align == components2d::Text::Align::Center ? flat.size.x * 0.5f : flat.size.x;
        } else {
            flat.size = glm::vec2(32.0f); // a Sprite: only the renderer knows
        }
        _flats.push_back(flat);
    }
    // In front first; of two on the same layer, the smallest.
    std::ranges::stable_sort(_flats, [](Flat const& a, Flat const& b) {
        return a.layer != b.layer ? a.layer > b.layer : a.size.x * a.size.y < b.size.x * b.size.y;
    });
}

void Viewport::draw_flats(ImDrawList& list, std::optional<ecs::entity> selected) const
{
    if (!_show_hud)
        return;
    auto const outline = [&](glm::vec2 position, glm::vec2 size, ImU32 color, float thickness) {
        glm::vec2 const low = glm::vec2(_screen) + position * _screen_zoom;
        glm::vec2 const high = low + size * _screen_zoom;
        list.AddRect({ low.x, low.y }, { high.x, high.y }, color, 0.0f, 0, thickness);
    };
    outline({ 0.0f, 0.0f }, glm::vec2(_screen.z, _screen.w) / _screen_zoom, IM_COL32(150, 160, 180, 160), 1.0f);
    for (Flat const& flat : _flats)
        if (selected != flat.entity)
            outline(flat.position, flat.size, IM_COL32(120, 190, 255, 60), 1.0f);
    for (Flat const& flat : _flats)
        if (selected == flat.entity)
            outline(flat.position, flat.size, kSelectedColor, 2.0f);
}

void Viewport::move_flat(ecs::registry& reg, ecs::entity entity, glm::vec2 to) const
{
    if (auto const *info = find_info(reg, "ui::Box"); info && info->find(reg, entity)) {
        ecs::FieldInfo const& offset = *find_field(*info, "offset");
        offset.set(info->find(reg, entity), to);
        record(reg, entity, *info, offset);
        return;
    }
    auto& transforms = reg.get_components<ecs::Transform>();
    if (!transforms.contains(entity))
        return;
    transforms[entity]->set_local_position({ to, transforms[entity]->get_local_position().z });
    ecs::ComponentInfo const& info = *find_info(reg, "ecs::Transform");
    record(reg, entity, info, *find_field(info, "position"));
}

bool Viewport::pull_flats(ecs::registry& reg, std::optional<ecs::entity>& selected)
{
    ImGuiIO const& io = ImGui::GetIO();
    glm::vec2 const cursor = (glm::vec2(io.MousePos.x, io.MousePos.y) - glm::vec2(_screen)) / _screen_zoom;

    if (_pulled && (!reg.is_entity_valid(_pulled->entity) || selected != _pulled->entity))
        _pulled.reset();
    if (_pulled) {
        glm::vec2 const by = cursor - _pulled->from;
        // A hand isn't that steady when it clicks.
        _pulled->moved = _pulled->moved || glm::length(by) * _screen_zoom > 3.0f;
        if (_pulled->moved) {
            // A screen drawn bigger (ui::Scale): its offsets aren't pixels.
            glm::vec2 scale{ 1.0f };
            if (auto& globals = reg.get_components<ecs::GlobalTransform>(); globals.contains(_pulled->entity) && find_info(reg, "ui::Box"))
                if (find_info(reg, "ui::Box")->find(reg, _pulled->entity))
                    scale = glm::max(glm::vec2(globals[_pulled->entity]->get_scale()), glm::vec2(0.01f));
            glm::vec2 to = glm::round(_pulled->start + by / scale);
            if (io.KeyCtrl)
                to = glm::round(to / 10.0f) * 10.0f;
            move_flat(reg, _pulled->entity, to);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (!_pulled->moved && _pulled->below)
                selected = _pulled->below;
            _pulled.reset();
        }
        return true;
    }
    if (!_show_hud || io.WantCaptureMouse || _looking || _panning)
        return false;

    // What fills the screen is behind everything: from the Outliner.
    glm::vec2 const whole = glm::vec2(_screen.z, _screen.w) / _screen_zoom - 1.0f;
    std::vector<ecs::entity> under;
    for (Flat const& flat : _flats) {
        glm::vec2 const inside = cursor - flat.position;
        if (inside.x >= 0.0f && inside.y >= 0.0f && inside.x <= flat.size.x && inside.y <= flat.size.y
            && (flat.size.x < whole.x || flat.size.y < whole.y))
            under.push_back(flat.entity);
    }
    if (under.empty())
        return false;
    if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        ImGui::SetTooltip("#%zu  %s", static_cast<std::size_t>(under.front()), entity_label(reg, under.front()).c_str());
        return true;
    }

    // The one selected stays, to be pulled even from under another.
    auto const found = selected ? std::ranges::find(under, *selected) : under.end();
    Pulled pulled{ under.front(), cursor, { 0.0f, 0.0f }, false, std::nullopt };
    if (found != under.end()) {
        pulled.entity = *found;
        pulled.below = std::next(found) == under.end() ? under.front() : *std::next(found);
    }
    selected = pulled.entity;
    if (auto const *info = find_info(reg, "ui::Box"); info && info->find(reg, pulled.entity))
        pulled.start = std::get<glm::vec2>(find_field(*info, "offset")->get(info->find(reg, pulled.entity)));
    else if (auto& transforms = reg.get_components<ecs::Transform>(); transforms.contains(pulled.entity))
        pulled.start = transforms[pulled.entity]->get_local_position();
    _pulled = pulled;
    return true;
}

void Viewport::draw(ecs::registry& reg, renderer::UiOverlay& overlay, std::optional<ecs::entity>& selected,
    glm::vec4 room, float dt)
{
    if (!_available)
        return;
    ImGuizmo::BeginFrame();
    ImGuizmo::AllowAxisFlip(false);
    // Z is up here, and blue as everywhere: ImGuizmo is given render space,
    // where that is y.
    ImGuizmo::Style const defaults;
    ImGuizmo::Style& style = ImGuizmo::GetStyle();
    style.Colors[ImGuizmo::DIRECTION_Y] = defaults.Colors[ImGuizmo::DIRECTION_Z];
    style.Colors[ImGuizmo::DIRECTION_Z] = defaults.Colors[ImGuizmo::DIRECTION_Y];
    style.Colors[ImGuizmo::PLANE_Y] = defaults.Colors[ImGuizmo::PLANE_Z];
    style.Colors[ImGuizmo::PLANE_Z] = defaults.Colors[ImGuizmo::PLANE_Y];

    control_camera(reg, overlay, selected, dt);
    _view = _camera.view(std::max(overlay.display_size.x, 1.0f), std::max(overlay.display_size.y, 1.0f));
    overlay.camera = _view;
    find_flats(reg, overlay, selected, room);
    overlay.hide_fog = !_show_fog;

    ImGui::SetNextWindowPos({ room.x + 8.0f, room.y + 8.0f });
    draw_toolbar(reg, selected);

    // Under the panels.
    ImDrawList& list = *ImGui::GetBackgroundDrawList();
    find_markers(reg);
    draw_colliders(reg, list, selected);
    if (selected)
        draw_selection(reg, list, *selected);
    draw_markers(list, selected);
    draw_flats(list, selected);
    if (pull_flats(reg, selected))
        return;
    bool const gizmo_has_mouse = selected && draw_gizmo(reg, list, *selected);

    ImGuiIO const& io = ImGui::GetIO();
    if (io.WantCaptureMouse || gizmo_has_mouse || _looking || _panning)
        return;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        selected = pick(reg, { io.MousePos.x, io.MousePos.y });
    else
        for (auto marker = _markers.rbegin(); marker != _markers.rend(); ++marker)
            if (glm::length(marker->on_screen - glm::vec2{ io.MousePos.x, io.MousePos.y }) <= kIconRadius + 3.0f) {
                ImGui::SetTooltip("#%zu  %s", static_cast<std::size_t>(marker->entity), entity_label(reg, marker->entity).c_str());
                break;
            }
}

}

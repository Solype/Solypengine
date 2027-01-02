#include "ecs/Command.hpp"
#include "graphics/ParticleMotion.hpp"
#include "graphics/Color.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "graphics/raylibrenderer/Shapes2D.hpp"
#include "graphics/Frustum.hpp"
#include "graphics/Picking.hpp"
#include "graphics/SceneOccluders.hpp"
#include "components/components2d.hpp"
#include "components/GlobalTransform.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

namespace renderer {

RaylibRenderSystem::RaylibRenderSystem(RaylibRenderer const& renderer)
    : _renderer(renderer)
{
}

inline ::Color to_raylib_color(renderer::Color const& c)
{
    return ::Color{
        static_cast<unsigned char>(c.r() * 255.f),
        static_cast<unsigned char>(c.g() * 255.f),
        static_cast<unsigned char>(c.b() * 255.f),
        static_cast<unsigned char>(c.a() * 255.f)
    };
}

// raylib's own, between two lines of a text (SetTextLineSpacing).
constexpr float kLineGap = 2.0f;

// XY scale as raylib wants it; z is ignored, this is a 2D renderer.
inline Vector2 to_raylib_scale2d(ecs::GlobalTransform const& global)
{
    Vec3 s = global.get_scale();
    return Vector2{ s.x, s.y };
}

// raylib's rotation params are degrees around the drawing plane's normal
// (Z for our 2D content), matching GlobalTransform::get_rotation()'s z.
inline float to_raylib_rotation_degrees(ecs::GlobalTransform const& global)
{
    return global.get_rotation().z;
}

// Transform's Z is otherwise unused by a 2D renderer — repurposed here as
// a parallax distance: z=0 (the default, so every existing entity is
// unaffected) sits exactly on the camera's own plane and moves normally;
// larger z reads as "further away" and drifts less than the camera as it
// moves; z approaching -1 reads as "closer" and drifts more. It's up to
// whoever places an entity to pick a z that gives the look they want —
// this just applies whatever they picked.
//
// Solved by finding the world position that, once the camera's own
// uniform transform (BeginMode2D) is applied on top, lands wherever the
// parallax-scaled offset from the camera target says it should: target +
// (world - target) * factor. No change to the camera pipeline itself.
inline Vector2 apply_parallax(Vector2 world_pos, float z, Vector2 camera_target, bool has_active_camera)
{
    if (!has_active_camera)
        return world_pos;

    float factor = 1.0f / std::max(1.0f + z, 0.01f);
    return {
        camera_target.x + (world_pos.x - camera_target.x) * factor,
        camera_target.y + (world_pos.y - camera_target.y) * factor
    };
}

inline Matrix to_raylib_matrix(glm::mat4 const& g)
{
    // Both column-major; raylib's struct just declares its fields row by
    // row (m0 m4 m8 m12 is the first row), so assign by name.
    Matrix r;
    r.m0 = g[0][0]; r.m1 = g[0][1]; r.m2 = g[0][2]; r.m3 = g[0][3];
    r.m4 = g[1][0]; r.m5 = g[1][1]; r.m6 = g[1][2]; r.m7 = g[1][3];
    r.m8 = g[2][0]; r.m9 = g[2][1]; r.m10 = g[2][2]; r.m11 = g[2][3];
    r.m12 = g[3][0]; r.m13 = g[3][1]; r.m14 = g[3][2]; r.m15 = g[3][3];
    return r;
}

inline glm::mat4 to_glm_matrix(Matrix const& m)
{
    return { m.m0, m.m1, m.m2, m.m3, m.m4, m.m5, m.m6, m.m7, m.m8, m.m9, m.m10, m.m11, m.m12, m.m13, m.m14, m.m15 };
}

// What places [-0.5, 0.5]^3 over [low, high], itself placed by `placement`.
inline glm::mat4 box_between(glm::mat4 const& placement, glm::vec3 low, glm::vec3 high)
{
    return glm::scale(glm::translate(placement, (low + high) * 0.5f), high - low);
}

// How many cells wide the picture of what hides the rest is: on a full HD screen,
// 7 pixels each.
constexpr int kHiddenCells = 256;

// A MeshRenderer and a Cuboid in render space, as raylib wants them (the
// mapping itself is shared with the ASCII renderer and SceneOccluders, see
// graphics/SceneOccluders.hpp).
inline Matrix raylib_mesh_matrix(ecs::GlobalTransform const& global, components3d::MeshRenderer const& mesh)
{
    return to_raylib_matrix(renderer::mesh_render_matrix(global, mesh));
}

inline Matrix raylib_cuboid_matrix(ecs::GlobalTransform const& global, components3d::Cuboid const& cuboid)
{
    return to_raylib_matrix(renderer::cuboid_render_matrix(global, cuboid));
}

// A flat dark disc on the ground under something in the air, so its
// landing spot reads at a glance. Darker and tighter the closer it gets
// to the ground. gameplay_pos is in gameplay space (z = altitude).
inline void draw_ground_shadow(Vec3 const& gameplay_pos, float radius)
{
    float const closeness = std::clamp(1.0f - gameplay_pos.z / 600.0f, 0.15f, 1.0f);
    float const shadow_radius = radius * (1.6f - 0.6f * closeness);
    DrawCylinder({ gameplay_pos.x, 0.05f, gameplay_pos.y }, shadow_radius, shadow_radius, 0.1f, 16,
        Fade(::BLACK, 0.7f * closeness));
}

inline Vector3 to_vector3(glm::vec3 v)
{
    return { v.x, v.y, v.z };
}

inline ::Camera3D to_raylib_camera(CameraView const& view)
{
    ::Camera3D camera{};
    camera.position = to_vector3(view.eye);
    camera.target = to_vector3(view.target);
    camera.up = to_vector3(view.up);
    camera.fovy = view.fov;
    camera.projection = CAMERA_PERSPECTIVE;
    return camera;
}

// One quad into rlgl's batch (inside rlBegin(RL_QUADS)): from its top-left
// corner, `across` to the top-right one, `down` to the bottom-left one,
// with texture coordinates u0..u1 x v0..v1 (v0 at the top).
inline void push_quad(glm::vec3 top_left, glm::vec3 across, glm::vec3 down,
    float u0, float v0, float u1, float v1)
{
    glm::vec3 const tl = top_left;
    glm::vec3 const tr = top_left + across;
    glm::vec3 const br = top_left + across + down;
    glm::vec3 const bl = top_left + down;
    rlTexCoord2f(u0, v0); rlVertex3f(tl.x, tl.y, tl.z);
    rlTexCoord2f(u0, v1); rlVertex3f(bl.x, bl.y, bl.z);
    rlTexCoord2f(u1, v1); rlVertex3f(br.x, br.y, br.z);
    rlTexCoord2f(u1, v0); rlVertex3f(tr.x, tr.y, tr.z);
}

// Where an entity's 2D component lands on the picture being drawn.
struct Placement2D {
    Vector2 position;
    Vector2 scale;
    float rotation;
};

// Bilinear within a layer, by the graphics card; between two of them, by the
// shader. Sent again only when the grid says it changed.
void RaylibRenderSystem::show_light_grid(LightGrid const& grid, SceneUniforms& scene)
{
    if (grid.empty())
        return;
    int const columns = static_cast<int>(std::ceil(std::sqrt(static_cast<float>(grid.size.z * grid.size.y) / static_cast<float>(grid.size.x))));
    int const rows = (grid.size.z + columns - 1) / columns;
    int const width = columns * grid.size.x;
    int const height = rows * grid.size.y;
    bool const other = _light_grid.id == 0 || _light_grid.width != width || _light_grid.height != height;
    if (other || _light_grid_revision != grid.revision) {
        _light_grid_revision = grid.revision;
        _light_grid_picture.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), {});
        auto const row = static_cast<std::size_t>(grid.size.x);
        for (int z = 0; z < grid.size.z; ++z)
            for (int y = 0; y < grid.size.y; ++y) {
                std::size_t const from = static_cast<std::size_t>(z * grid.size.y + y) * row;
                std::size_t const to = static_cast<std::size_t>(z / columns * grid.size.y + y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(z % columns) * row;
                std::copy_n(grid.cells.begin() + static_cast<std::ptrdiff_t>(from), row, _light_grid_picture.begin() + static_cast<std::ptrdiff_t>(to));
            }
        if (other) {
            if (_light_grid.id != 0)
                UnloadTexture(_light_grid);
            _light_grid = LoadTextureFromImage({ _light_grid_picture.data(), width, height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 });
            SetTextureFilter(_light_grid, TEXTURE_FILTER_BILINEAR);
            SetTextureWrap(_light_grid, TEXTURE_WRAP_CLAMP);
        } else {
            UpdateTexture(_light_grid, _light_grid_picture.data());
        }
    }
    scene.grid_texture = _light_grid.id;
    scene.grid_corner = { grid.corner.x, grid.corner.y, grid.corner.z };
    scene.grid_size = { static_cast<float>(grid.size.x), static_cast<float>(grid.size.y), static_cast<float>(grid.size.z) };
    scene.grid_cell = grid.cell;
    scene.grid_columns = static_cast<float>(columns);
    scene.grid_most = grid.most;
    scene.grid_sky = grid.sky;
}

void RaylibRenderSystem::load_relief(ReliefMesh& ready, components3d::Relief const& relief)
{
    if (ready.mesh.vaoId != 0)
        UnloadMesh(ready.mesh);
    ready.mesh = Mesh{};
    ready.revision = relief.revision;
    std::size_t const points = std::min(relief.points.size(), relief.normals.size());
    ready.mesh.vertexCount = static_cast<int>(points);
    ready.mesh.triangleCount = static_cast<int>(relief.corners.size() / 3);
    ready.mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned int>(points * 3 * sizeof(float))));
    ready.mesh.normals = static_cast<float*>(MemAlloc(static_cast<unsigned int>(points * 3 * sizeof(float))));
    ready.mesh.texcoords = static_cast<float*>(MemAlloc(static_cast<unsigned int>(points * 2 * sizeof(float))));
    ready.mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned int>(relief.corners.size() * sizeof(unsigned short))));
    if (relief.tints.size() >= points && points > 0)
        ready.mesh.colors = static_cast<unsigned char*>(MemAlloc(static_cast<unsigned int>(points * 4)));
    ready.low = ready.high = points == 0 ? glm::vec3(0.0f) : swap_yz(relief.points.front());
    for (std::size_t i = 0; i < points; ++i) {
        glm::vec3 const at = swap_yz(relief.points[i]), normal = swap_yz(relief.normals[i]);
        ready.low = glm::min(ready.low, at);
        ready.high = glm::max(ready.high, at);
        for (int axis = 0; axis < 3; ++axis) {
            ready.mesh.vertices[i * 3 + static_cast<std::size_t>(axis)] = at[axis];
            ready.mesh.normals[i * 3 + static_cast<std::size_t>(axis)] = normal[axis];
        }
        if (ready.mesh.colors != nullptr) {
            ::Color const tint = to_raylib_color(relief.tints[i]);
            std::memcpy(ready.mesh.colors + i * 4, &tint, 4);
        }
    }
    // Swapping two axes turns them the other way around.
    for (std::size_t i = 0; i + 2 < relief.corners.size(); i += 3) {
        ready.mesh.indices[i] = relief.corners[i];
        ready.mesh.indices[i + 1] = relief.corners[i + 2];
        ready.mesh.indices[i + 2] = relief.corners[i + 1];
    }
    UploadMesh(&ready.mesh, false);
}

void RaylibRenderSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    (void)command;
    _renderer.reload_shaders_if_changed();

    BeginDrawing();
    float const since_last = GetFrameTime();

    auto is_visible = [&sys_con](ecs::entity entity) {
        auto &vis = sys_con.get<components2d::Visibility>(entity);
        return !vis || vis->visible;
    };

    auto opacity_of = [&sys_con](ecs::entity entity) {
        auto &opacity = sys_con.get<components2d::Opacity>(entity);
        return opacity ? std::clamp(opacity->value, 0.0f, 1.0f) : 1.0f;
    };

    auto window_info = sys_con.resource<WindowInfo>();
    ::Color const clear_color = window_info.is_valid() ? to_raylib_color(window_info->clear_color) : ::BLACK;

    if (window_info.is_valid() && _applied_cursor_mode != window_info->effective_cursor_mode()) {
        _applied_cursor_mode = window_info->effective_cursor_mode();
        _renderer.set_cursor_mode(*_applied_cursor_mode);
    }

    if (window_info.is_valid() && _fullscreen != window_info->fullscreen) {
        _fullscreen = window_info->fullscreen;
        _renderer.set_fullscreen(_fullscreen);
    }

    if (window_info.is_valid() && _vsync != window_info->vsync) {
        _vsync = window_info->vsync;
        _renderer.set_vsync(_vsync);
    }

    // --- 2D camera ---
    // First active Camera2D wins; its world position comes from the
    // camera entity's own GlobalTransform, like everything else. offset
    // (screen point the target maps to) isn't camera state — it's derived
    // from the window size, defaulting to screen center.
    bool has_active_camera = false;
    ::Camera2D camera{};
    for (auto [entity, cam] : sys_con.query<components2d::Camera2D>())
    {
        if (!cam.active) {
            continue;
        }

        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        Vector2 target = global
            ? Vector2{ global->matrix[3][0], global->matrix[3][1] }
            : Vector2{ 0.0f, 0.0f };

        camera.target = target;
        camera.offset = window_info.is_valid()
            ? Vector2{ window_info->width / 2.0f, window_info->height / 2.0f }
            : Vector2{ 0.0f, 0.0f };
        camera.rotation = cam.rotation;
        camera.zoom = cam.zoom;
        has_active_camera = true;
        break;
    }

    // --- Environment and lights --- (shared by every 3D view drawn below;
    // render space, see components3d::Light)
    auto environment_resource = sys_con.resource<Environment>();
    // A copy, taken under the resource's lock (held for the whole
    // expression by the LockedAccess temporary).
    Environment environment = environment_resource.is_valid()
        ? *environment_resource.operator->().operator->()
        : Environment{};

    constexpr float kLeastLines = 480.0f;
    // How large the 3D is this time, by how long the card took for the last ones.
    std::optional<float> const took = _card.take();
    float scale = environment.render_scale;
    if (environment.render_fps > 0.0f) {
        if (took)
            _scale.follow(*took, since_last, environment.render_fps, kLeastLines / std::max(static_cast<float>(GetRenderHeight()) * scale, 1.0f));
        scale *= _scale.now();
        _card.start();
    } else
        _scale.reset();
    if (window_info.is_valid())
        window_info->render_scale = scale;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    // What a tool changes of the screen's picture (the editor).
    std::optional<CameraView> tool_camera;
    bool hide_2d = false;
    std::optional<glm::vec4> frame_2d;
    if (auto overlay = sys_con.resource<UiOverlay>(); overlay.is_valid()) {
        tool_camera = overlay->camera;
        hide_2d = overlay->hide_2d;
        frame_2d = overlay->frame_2d;
        environment.fog = environment.fog && !overlay->hide_fog;
    }
#endif

    SceneUniforms base_scene;
    base_scene.ambient = { 0.0f, 0.0f, 0.0f };
    // Every light: each view gets the kMaxLights that matter most to it
    // (select_lights, below). The first directional one casts shadows.
    std::vector<SceneUniforms::Light>& all_lights = _all_lights;
    all_lights.clear();
    int shadow_light = -1; // in all_lights
    std::vector<std::pair<std::size_t, std::size_t>> shadow_lamps; // the same, of those with Light::shadows, and their entity
    bool any_light = false;
    for (auto [entity, light] : sys_con.query<components3d::Light>())
    {
        any_light = true;
        Vector3 const color{
            light.color.r() * light.intensity,
            light.color.g() * light.intensity,
            light.color.b() * light.intensity };

        if (light.type == components3d::Light::Type::Ambient) {
            base_scene.ambient = Vector3Add(base_scene.ambient, color);
            continue;
        }

        // `direction` is in the entity's own space: turn it by the
        // entity's rotation (if it has one), then map it to render axes.
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        glm::vec3 direction = light.direction;
        if (global)
            direction = glm::mat3(global->matrix) * direction;
        if (glm::length(direction) > 1e-6f)
            direction = glm::normalize(direction);

        SceneUniforms::Light out;
        out.color = color;
        out.direction = { direction.x, direction.z, direction.y };
        out.range = light.range;
        out.stopped = light.stopped;
        if (light.shadows && global && (light.type == components3d::Light::Type::Point || light.type == components3d::Light::Type::Spot))
            shadow_lamps.emplace_back(all_lights.size(), static_cast<std::size_t>(entity));
        if (global) {
            Vec3 const pos = global->get_position();
            out.position = { pos.x, pos.z, pos.y };
        }

        switch (light.type) {
            case components3d::Light::Type::Directional:
                out.type = SceneUniforms::LightType::Directional;
                if (shadow_light < 0)
                    shadow_light = static_cast<int>(all_lights.size());
                break;
            case components3d::Light::Type::Point:
                if (!global)
                    continue;
                out.type = SceneUniforms::LightType::Point;
                break;
            case components3d::Light::Type::Spot:
                if (!global)
                    continue;
                out.type = SceneUniforms::LightType::Spot;
                out.inner_cos = std::cos(glm::radians(light.inner_angle));
                out.outer_cos = std::cos(glm::radians(std::max(light.outer_angle, light.inner_angle + 0.1f)));
                break;
            case components3d::Light::Type::Ambient:
                break;
        }
        all_lights.push_back(out);
    }
    // No lights at all: fully lit, i.e. exactly what an unlit scene
    // looked like.
    if (!any_light)
        base_scene.ambient = { 1.0f, 1.0f, 1.0f };

    base_scene.time = static_cast<float>(GetTime());
    base_scene.specular_strength = any_light ? environment.specular_strength : 0.0f;
    base_scene.shininess = environment.shininess;
    base_scene.exposure = environment.filmic && any_light ? environment.exposure : 0.0f;
    base_scene.ground_light = { environment.ground_light.r(), environment.ground_light.g(), environment.ground_light.b() };
    base_scene.detailed = environment.detailed;
    _renderer.load_surface_pictures(environment.surface_pictures);
    base_scene.reflections = environment.reflections;
    base_scene.fog = environment.fog;
    base_scene.fog_color = { environment.fog_color.r(), environment.fog_color.g(), environment.fog_color.b() };
    base_scene.fog_start = environment.fog_start;
    base_scene.fog_end = environment.fog_end;

    if (auto grid = sys_con.resource<LightGrid>(); grid.is_valid())
        show_light_grid(*grid.operator->().operator->(), base_scene);

    // The lights for a view looking at `focus` (render space), at most
    // kMaxLights: directional ones first (the shadow caster, if any, at
    // index 0 — returned, -1 without one), then point and spot lights,
    // those whose reach comes closest to `focus` first (torches along a
    // corridor: the ones around the player).
    auto select_lights = [&](SceneUniforms& scene, glm::vec3 focus) {
        std::size_t const max_lights = static_cast<std::size_t>(SceneUniforms::kMaxLights);
        scene.lights.clear();
        int shadow = -1;
        if (shadow_light >= 0) {
            scene.lights.push_back(all_lights[static_cast<std::size_t>(shadow_light)]);
            shadow = 0;
        }
        std::vector<std::pair<float, std::size_t>> local;
        for (std::size_t i = 0; i < all_lights.size(); ++i) {
            SceneUniforms::Light const& light = all_lights[i];
            if (light.type == SceneUniforms::LightType::Directional) {
                if (static_cast<int>(i) != shadow_light && scene.lights.size() < max_lights)
                    scene.lights.push_back(light);
                continue;
            }
            glm::vec3 const position{ light.position.x, light.position.y, light.position.z };
            local.emplace_back(glm::length(position - focus) - light.range, i);
        }
        std::size_t const room = max_lights - std::min(max_lights, scene.lights.size());
        if (local.size() > room) {
            std::partial_sort(local.begin(), local.begin() + static_cast<std::ptrdiff_t>(room), local.end());
            local.resize(room);
        }
        for (auto const& [score, i] : local)
            scene.lights.push_back(all_lights[i]);
        return shadow;
    };

    // Opaque cuboids and spheres without a Material, gathered by look
    // (color, specular) and drawn a batch at a time (instanced), see
    // flush_batches in render_world.
    auto batch_key = [](::Color color, float specular, components3d::Surface surface = components3d::Surface::Flat) {
        std::uint32_t specular_bits = 0;
        static_assert(sizeof(specular_bits) == sizeof(specular));
        std::memcpy(&specular_bits, &specular, sizeof(specular));
        // The surface in place of its last bits, which nobody sees.
        static_assert(static_cast<int>(components3d::Surface::Carpet) <= 15);
        specular_bits = (specular_bits & ~15u) | static_cast<std::uint32_t>(surface);
        return (static_cast<std::uint64_t>(color.r) << 56) | (static_cast<std::uint64_t>(color.g) << 48)
            | (static_cast<std::uint64_t>(color.b) << 40) | (static_cast<std::uint64_t>(color.a) << 32)
            | specular_bits;
    };

    // The shadow map, rendered once a frame (for the screen's view, or the
    // first one drawn without a screen camera) and shared by every view:
    // a render target's camera sees the screen's shadows, not its own.
    struct SharedShadows {
        bool done = false;  // tried this frame
        bool real = false;  // and rendered
        Matrix light_view_projection{};
        unsigned int shadow_map = 0;
        float shadow_texel = 0.0f;
        float shadow_world_texel = 0.0f;
    } shared_shadows;

    auto material_of = [&sys_con](ecs::entity entity) -> components3d::Material const* {
        auto &material = sys_con.get<components3d::Material>(entity);
        return (material && (material->shader.value() != 0 || material->texture.value() != 0)) ? &*material : nullptr;
    };

    // Billboards and Text3D, in the 3D pass of `view`: after the opaque
    // world, farthest first. Unlit, fogged like the rest. Batched through
    // rlgl as textured quads (the default shader), corners computed here.
    auto draw_billboards = [&](CameraView const& view, std::size_t target_id) {
        struct Item {
            float distance;
            ecs::entity entity;
            enum class Kind { Billboard, Text, Particles } kind;
            glm::vec3 position; // render space, offset included
        };
        std::vector<Item> items;
        for (auto [entity, billboard] : sys_con.query<components3d::Billboard>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global)
                continue;
            glm::vec3 const position = swap_yz(global->get_position() + billboard.offset);
            items.push_back({ glm::length(position - view.eye), entity, Item::Kind::Billboard, position });
        }
        for (auto [entity, text] : sys_con.query<components3d::Text3D>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global || text.content.empty())
                continue;
            glm::vec3 const position = swap_yz(global->get_position() + text.offset);
            items.push_back({ glm::length(position - view.eye), entity, Item::Kind::Text, position });
        }
        Frustum const seen(view);
        for (auto [entity, particles] : sys_con.query<components3d::Particles>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global || particles_over(particles))
                continue;
            glm::vec3 const position = swap_yz(global->get_position());
            if (seen.sees_sphere(position, particles_reach(particles)))
                items.push_back({ glm::length(position - view.eye), entity, Item::Kind::Particles, position });
        }
        if (items.empty())
            return;
        std::sort(items.begin(), items.end(), [](Item const& a, Item const& b) { return a.distance > b.distance; });

        auto fogged = [&](renderer::Color const& color, float distance) {
            ::Color c = to_raylib_color(color);
            if (!environment.fog)
                return c;
            float const fog = std::clamp((distance - environment.fog_start)
                / std::max(environment.fog_end - environment.fog_start, 0.0001f), 0.0f, 1.0f);
            ::Color const f = to_raylib_color(environment.fog_color);
            c.r = static_cast<unsigned char>(c.r + (f.r - c.r) * fog);
            c.g = static_cast<unsigned char>(c.g + (f.g - c.g) * fog);
            c.b = static_cast<unsigned char>(c.b + (f.b - c.b) * fog);
            return c;
        };
        auto quad = push_quad;

        // Visible from both sides (a Fixed panel seen from behind). Hidden by the
        // world but not by each other: the clear corners of one would cut a hole
        // in those behind.
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        rlDisableDepthMask();
        for (Item const& item : items) {
            auto &global = sys_con.get<ecs::GlobalTransform>(item.entity);
            Vec3 const scale = global->get_scale();
            glm::vec3 const position = item.position;

            if (item.kind == Item::Kind::Particles) {
                auto &particles = sys_con.get<components3d::Particles>(item.entity);
                unsigned int texture_id = rlGetTextureIdDefault();
                if (particles->texture.value() != 0) {
                    Texture2D const* texture = _renderer.get_texture(particles->texture);
                    if (texture == nullptr)
                        continue;
                    texture_id = texture->id;
                } else if (particles->shape == components3d::Particles::Shape::Soft) {
                    texture_id = _renderer.soft_spot();
                }
                bool const turned = texture_id != rlGetTextureIdDefault();
                glm::vec3 right;
                glm::vec3 up;
                facing_basis(components3d::Facing::Camera, *global, position, view, right, up);
                float const floor = particles->floor - global->get_position().z;
                if (particles->glows)
                    BeginBlendMode(BLEND_ADDITIVE);
                rlSetTexture(texture_id);
                rlBegin(RL_QUADS);
                for (std::uint32_t i = 0; i < particles->count; ++i) {
                    auto const one = particle_of(*particles, i, floor);
                    if (!one || one->color.a <= 0.004f)
                        continue;
                    glm::vec3 const at = position + swap_yz(one->at);
                    // Thinner as the eye goes into it: no picture over the whole screen.
                    float const away = glm::length(at - view.eye);
                    float const thick = one->color.a * std::min(away / std::max(one->size, 1e-3f), 1.0f);
                    ::Color const c = fogged(renderer::Color(one->color.r, one->color.g, one->color.b, thick), away);
                    rlColor4ub(c.r, c.g, c.b, c.a);
                    glm::vec4 const picture = particle_frame(*particles, one->part);
                    glm::vec3 const way = swap_yz(one->at - one->tail);
                    glm::vec3 const across = glm::cross(way, at - view.eye);
                    if (particles->stretch > 0.0f && glm::length(across) > 1e-4f) {
                        glm::vec3 const wide = glm::normalize(across) * one->size;
                        quad(at - wide * 0.5f, wide, -way, picture.x, picture.y, picture.x + picture.z, picture.y + picture.w);
                        continue;
                    }
                    // Turned about its middle. Plain squares stay straight, unless they spin.
                    float const roll = turned || particles->spin != 0.0f ? one->roll : 0.0f;
                    glm::vec3 const x = (right * std::cos(roll) + up * std::sin(roll)) * one->size;
                    glm::vec3 const y = (up * std::cos(roll) - right * std::sin(roll)) * one->size;
                    quad(at - x * 0.5f + y * 0.5f, x, -y, picture.x, picture.y, picture.x + picture.z, picture.y + picture.w);
                }
                rlEnd();
                rlSetTexture(0);
                if (particles->glows)
                    EndBlendMode();
                continue;
            }

            if (item.kind == Item::Kind::Billboard) {
                auto &billboard = sys_con.get<components3d::Billboard>(item.entity);
                unsigned int texture_id = rlGetTextureIdDefault();
                if (billboard->texture.value() != 0) {
                    Texture2D const* texture = _renderer.get_texture(billboard->texture);
                    if (texture == nullptr || billboard->texture.value() == target_id)
                        continue;
                    texture_id = texture->id;
                }
                // Shared with pick_billboard, so what is clicked is what is seen.
                Panel const panel = billboard_panel(*billboard, *global, view);
                ::Color const c = fogged(billboard->tint, item.distance);

                rlSetTexture(texture_id);
                rlBegin(RL_QUADS);
                rlColor4ub(c.r, c.g, c.b, c.a);
                quad(panel.top_left, panel.across, panel.down, 0.0f, 0.0f, 1.0f, 1.0f);
                rlEnd();
                rlSetTexture(0);
                continue;
            }

            auto &text = sys_con.get<components3d::Text3D>(item.entity);
            Font const* custom_font = _renderer.get_font(text->font);
            Font const font = custom_font ? *custom_font : GetFontDefault();
            if (font.baseSize <= 0 || font.texture.id == 0)
                continue;
            glm::vec3 right;
            glm::vec3 up;
            facing_basis(text->facing, *global, position, view, right, up);

            // Laid out in font pixels (x right, y down from the block's
            // top), then mapped to the world: `unit` world units a pixel.
            constexpr float kSpacing = 1.0f;
            float const base = static_cast<float>(font.baseSize);
            float const line_height = base * 1.15f;
            float const unit = text->size * scale.z / base;
            std::vector<std::string> lines;
            for (std::size_t start = 0;;) {
                std::size_t const end = text->content.find('\n', start);
                lines.push_back(text->content.substr(start, end == std::string::npos ? std::string::npos : end - start));
                if (end == std::string::npos)
                    break;
                start = end + 1;
            }
            float const block_height = base + line_height * static_cast<float>(lines.size() - 1);
            float const tex_w = static_cast<float>(font.texture.width);
            float const tex_h = static_cast<float>(font.texture.height);
            float const pad = static_cast<float>(font.glyphPadding);
            ::Color const c = fogged(text->color, item.distance);
            auto to_world = [&](float x, float y) { return position + right * (x * unit) + up * ((block_height - y) * unit); };

            rlSetTexture(font.texture.id);
            rlBegin(RL_QUADS);
            rlColor4ub(c.r, c.g, c.b, c.a);
            for (std::size_t l = 0; l < lines.size(); ++l) {
                std::string const& line = lines[l];
                float const width = MeasureTextEx(font, line.c_str(), base, kSpacing).x;
                float pen = 0.0f;
                if (text->align == components3d::Text3D::Align::Center)
                    pen = -width * 0.5f;
                else if (text->align == components3d::Text3D::Align::Right)
                    pen = -width;
                float const top = line_height * static_cast<float>(l);
                for (std::size_t i = 0; i < line.size();) {
                    int bytes = 0;
                    int const codepoint = GetCodepointNext(line.c_str() + i, &bytes);
                    i += static_cast<std::size_t>(std::max(bytes, 1));
                    int const index = GetGlyphIndex(font, codepoint);
                    GlyphInfo const& glyph = font.glyphs[index];
                    Rectangle const& rec = font.recs[index];
                    if (codepoint != ' ' && codepoint != '\t') {
                        float const x = pen + static_cast<float>(glyph.offsetX) - pad;
                        float const y = top + static_cast<float>(glyph.offsetY) - pad;
                        float const w = rec.width + 2.0f * pad;
                        float const h = rec.height + 2.0f * pad;
                        quad(to_world(x, y), right * (w * unit), -up * (h * unit),
                            (rec.x - pad) / tex_w, (rec.y - pad) / tex_h,
                            (rec.x - pad + w) / tex_w, (rec.y - pad + h) / tex_h);
                    }
                    pen += (glyph.advanceX == 0 ? rec.width : static_cast<float>(glyph.advanceX)) + kSpacing;
                }
            }
            rlEnd();
            rlSetTexture(0);
        }
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
        rlEnableBackfaceCulling();
    };

    // What is around each lamp with shadows, from it, once a frame: the closest lamps
    // to what the first view looks at. Only the sides where something changed.
    // What is still is kept apart, as for the sun: where only a few things move, only
    // those are drawn again.
    bool lamps_done = false;
    auto draw_lamp_shadows = [&](CameraView const& view) {
        if (std::exchange(lamps_done, true) || shadow_lamps.empty())
            return;
        auto const place_of = [&](std::size_t i) { return glm::vec3(all_lights[i].position.x, all_lights[i].position.y, all_lights[i].position.z); };
        std::ranges::sort(shadow_lamps, {}, [&](auto const& one) { return glm::distance(place_of(one.first), view.target) - all_lights[one.first].range; });
        if (shadow_lamps.size() > _lamp_rows.size())
            shadow_lamps.resize(_lamp_rows.size());
        if (!_renderer.room_for_lamp_shadows(static_cast<int>(shadow_lamps.size())))
            _lamp_rows = {};
        if (_renderer.lamp_shadow_map() == 0)
            return;

        constexpr std::uint64_t kStart = 14695981039346656037ull;
        auto const add = [](std::uint64_t& to, std::uint64_t what) { to = (to ^ what) * 1099511628211ull; to ^= to >> 29; };
        auto const add_placement = [&](std::uint64_t& to, glm::mat4 const& m) {
            std::array<std::uint64_t, 8> parts;
            static_assert(sizeof(parts) == sizeof(m));
            std::memcpy(parts.data(), &m, sizeof(m));
            for (std::uint64_t const part : parts)
                add(to, part);
        };
        auto const longest = [](glm::mat4 const& m) { return std::max({ glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])) }); };
        auto const casts = [](::Color color, components3d::Surface surface) { return color.a == 255 && surface != components3d::Surface::Glow; };
        auto const may_cast = [&](Caster::Kind kind, ecs::entity entity, glm::vec3 center, float radius, glm::mat4 const& placement, std::uint64_t more) {
            std::uint64_t look = kStart;
            add(look, static_cast<std::uint64_t>(static_cast<std::size_t>(entity)) * 8 + static_cast<std::uint64_t>(kind));
            add(look, more);
            add_placement(look, placement);
            std::size_t const id = static_cast<std::size_t>(entity);
            if (id >= _last_looks.size())
                _last_looks.resize(id + 1);
            // For a while: a weapon in the hands of a held pose (AnimationLayers::every) moves again soon.
            constexpr std::uint32_t kSettled = 8;
            LastLook& last = _last_looks[id][static_cast<std::size_t>(kind)];
            last.same = std::exchange(last.look, look) == look ? std::min(last.same + 1, kSettled) : 0;
            bool const still = last.same >= kSettled;
            _casters.push_back({ kind, entity, center, radius, to_raylib_matrix(placement), look, still });
        };
        // The same row as before for a lamp that had one.
        std::array<bool, std::tuple_size_v<decltype(_lamp_rows)>> used{};
        std::vector<int> rows(shadow_lamps.size(), -1);
        for (std::size_t i = 0; i < shadow_lamps.size(); ++i)
            for (std::size_t row = 0; row < _lamp_rows.size(); ++row)
                if (_lamp_rows[row].taken && _lamp_rows[row].lamp == shadow_lamps[i].second) {
                    rows[i] = static_cast<int>(row);
                    used[row] = true;
                }
        int next = 0;
        for (std::size_t i = 0; i < shadow_lamps.size(); ++i)
            if (rows[i] < 0) {
                while (used[static_cast<std::size_t>(next)])
                    ++next;
                rows[i] = next;
                used[static_cast<std::size_t>(next)] = true;
                _lamp_rows[static_cast<std::size_t>(next)] = { shadow_lamps[i].second, true, {} };
            }

        // Nothing one lights is in view: as it was, until something is. By what hid what a frame ago.
        // But if another camera, on a screen in the world, may see what this one doesn't.
        Frustum const in_sight(view);
        bool one_view = true;
        for (auto [entity, cam] : sys_con.query<components3d::Camera>())
            one_view = one_view && !(cam.active && cam.target.value() != 0);
        std::vector<char> awake(shadow_lamps.size(), true);
        std::vector<glm::vec4> around; // the others, and how far they light
        for (std::size_t i = 0; i < shadow_lamps.size(); ++i) {
            glm::vec3 const from = place_of(shadow_lamps[i].first);
            float const range = all_lights[shadow_lamps[i].first].range;
            awake[i] = !one_view || std::ranges::count(_lamp_rows[static_cast<std::size_t>(rows[i])].made_of, std::uint64_t{ 0 }) > 0
                || (in_sight.sees_sphere(from, range) && !_in_view.hidden.hides(box_between(glm::mat4(1.0f), from - range, from + range)));
            if (awake[i])
                around.emplace_back(from, range);
        }
        // Within the cube of one, as its sides see it.
        auto const near_one = [&](glm::vec3 center, float radius) {
            return std::ranges::any_of(around, [&](glm::vec4 const& lamp) {
                glm::vec3 const way = glm::abs(center - glm::vec3(lamp));
                return std::max({ way.x, way.y, way.z }) <= lamp.w * 1.02f + radius * 2.6f;
            });
        };
        _casters.clear();
        for (auto [entity, cuboid] : sys_con.query<components3d::Cuboid>()) {
            auto& global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global || !casts(to_raylib_color(cuboid.color), cuboid.surface))
                continue;
            // Its box is as large at most, wherever it turns.
            if (!near_one(swap_yz(global->get_position()), glm::length(cuboid.size) * longest(global->matrix)))
                continue;
            glm::mat4 const box = cuboid_render_matrix(*global, cuboid);
            may_cast(Caster::Kind::Box, entity, glm::vec3(box[3]), 0.5f * (glm::length(glm::vec3(box[0])) + glm::length(glm::vec3(box[1])) + glm::length(glm::vec3(box[2]))), box, 0);
        }
        for (auto [entity, chunk] : sys_con.query<components3d::CuboidChunk>()) {
            auto& global = sys_con.get<ecs::GlobalTransform>(entity);
            if (chunk.boxes().empty() || !is_visible(entity) || !global)
                continue;
            RenderSphere const bounds = chunk_render_bounds(*global, chunk);
            if (!near_one(bounds.center, bounds.radius))
                continue;
            // Flames and the like: all of it shines.
            if (std::ranges::none_of(chunk.boxes(), [&](auto const& box) { return casts(to_raylib_color(box.color), box.surface); }))
                continue;
            may_cast(Caster::Kind::Chunk, entity, bounds.center, bounds.radius, entity_render_matrix(*global), chunk.revision());
        }
        for (auto [entity, sphere] : sys_con.query<components3d::Sphere3D>()) {
            auto& global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global || sphere.color.a() < 1.0f)
                continue;
            float const radius = sphere_render_radius(sphere, *global);
            glm::vec3 const center = sphere_render_center(sphere, *global);
            if (!near_one(center, radius))
                continue;
            may_cast(Caster::Kind::Ball, entity, center, radius, glm::scale(glm::translate(glm::mat4(1.0f), center), glm::vec3(radius)), 0);
        }
        for (auto [entity, relief] : sys_con.query<components3d::Relief>()) {
            auto& global = sys_con.get<ecs::GlobalTransform>(entity);
            if (relief.corners.empty() || !is_visible(entity) || !global || !casts(to_raylib_color(relief.color), relief.surface))
                continue;
            ReliefMesh& ready = _relief_meshes[static_cast<std::size_t>(entity)];
            ready.last_drawn = _frames_drawn;
            if (ready.mesh.vaoId == 0 || ready.revision != relief.revision)
                load_relief(ready, relief);
            glm::mat4 const placement = entity_render_matrix(*global);
            may_cast(Caster::Kind::Relief, entity, glm::vec3(placement * glm::vec4((ready.low + ready.high) * 0.5f, 1.0f)),
                0.5f * glm::length(ready.high - ready.low) * longest(placement), placement, relief.revision);
        }
        for (auto [entity, mesh] : sys_con.query<components3d::MeshRenderer>()) {
            auto& global = sys_con.get<ecs::GlobalTransform>(entity);
            glm::vec3 low, high;
            if (!is_visible(entity) || !global || !mesh.shadow || mesh.tint.a() < 1.0f || !_renderer.model_bounds(mesh.model, low, high))
                continue;
            glm::mat4 const placement = mesh_render_matrix(*global, mesh);
            std::uint64_t more = mesh.model.value();
            float reach = 0.5f * glm::length(high - low) * longest(placement);
            auto& animation = sys_con.get<components3d::SkeletalAnimation>(entity);
            auto& pose = sys_con.get<components3d::Pose>(entity);
            bool const posed = static_cast<bool>(pose);
            // Its arms may be out of its box at rest.
            if (animation || posed)
                reach *= 1.5f;
            glm::vec3 const center(placement * glm::vec4((low + high) * 0.5f, 1.0f));
            if (!near_one(center, reach))
                continue;
            if (animation) {
                std::uint32_t time = 0;
                std::memcpy(&time, &animation->time, sizeof(time));
                add(more, (static_cast<std::uint64_t>(static_cast<std::uint32_t>(animation->clip)) << 32) | time);
            }
            if (posed)
                add(more, pose->revision);
            may_cast(Caster::Kind::Model, entity, center, reach, placement, more);
        }

        bool drawing = false;
        std::vector<Caster const*> resting, moving;
        std::vector<Matrix> cubes, balls;
        auto const draw_casters = [&](std::vector<Caster const*> const& these) {
            cubes.clear();
            balls.clear();
            for (Caster const* one : these) {
                if (one->kind == Caster::Kind::Box) {
                    cubes.push_back(one->placement);
                } else if (one->kind == Caster::Kind::Ball) {
                    balls.push_back(one->placement);
                } else if (one->kind == Caster::Kind::Chunk) {
                    glm::mat4 const placement = entity_render_matrix(*sys_con.get<ecs::GlobalTransform>(one->entity));
                    for (components3d::CuboidChunk::Box const& box : sys_con.get<components3d::CuboidChunk>(one->entity)->boxes())
                        if (casts(to_raylib_color(box.color), box.surface))
                            cubes.push_back(to_raylib_matrix(chunk_box_render_matrix(placement, box)));
                } else if (one->kind == Caster::Kind::Relief) {
                    _renderer.draw_relief(_relief_meshes[static_cast<std::size_t>(one->entity)].mesh, one->placement, ::WHITE, 0.0f, components3d::Surface::Flat);
                } else {
                    components3d::MeshRenderer const& mesh = *sys_con.get<components3d::MeshRenderer>(one->entity);
                    auto& animation = sys_con.get<components3d::SkeletalAnimation>(one->entity);
                    auto& pose = sys_con.get<components3d::Pose>(one->entity);
                    _renderer.draw_model(mesh.model, one->placement, ::WHITE, animation ? animation->clip : -1, animation ? animation->time : 0.0f,
                        animation ? animation->looping : true, 0.0f, nullptr, pose ? &*pose : nullptr, nullptr);
                }
            }
            if (!cubes.empty() && !_renderer.draw_cubes_instanced(cubes.data(), static_cast<int>(cubes.size()), ::WHITE, 0.0f))
                for (Matrix const& cube : cubes)
                    _renderer.draw_cube(cube, ::WHITE, 0.0f);
            constexpr int kDetail = 3;
            if (!balls.empty() && !_renderer.draw_spheres_instanced(balls.data(), static_cast<int>(balls.size()), ::WHITE, 0.0f, kDetail))
                for (Matrix const& m : balls)
                    _renderer.draw_sphere({ m.m12, m.m13, m.m14 }, m.m0, ::WHITE, 0.0f, nullptr, kDetail);
        };
        for (std::size_t i = 0; i < shadow_lamps.size(); ++i) {
            SceneUniforms::Light& lamp = all_lights[shadow_lamps[i].first];
            LampRow& row = _lamp_rows[static_cast<std::size_t>(rows[i])];
            glm::vec3 const from = place_of(shadow_lamps[i].first);
            if (!awake[i]) {
                lamp.shadow_row = rows[i];
                continue;
            }
            for (int side = 0; side < 6; ++side) {
                int const axis = side / 2;
                float const sign = side % 2 == 0 ? 1.0f : -1.0f;
                // What it lights on that side is out of view: as it was, until it isn't.
                if (one_view && row.made_of[static_cast<std::size_t>(side)] != 0) {
                    std::array<glm::vec3, 5> all{ from, from, from, from, from };
                    for (std::size_t corner = 0; corner < 4; ++corner) {
                        all[corner][axis] += sign * lamp.range;
                        all[corner][(axis + 1) % 3] += (corner & 1 ? 1.05f : -1.05f) * lamp.range;
                        all[corner][(axis + 2) % 3] += (corner & 2 ? 1.05f : -1.05f) * lamp.range;
                    }
                    if (!in_sight.sees_between(all))
                        continue;
                }
                std::uint64_t made_of = kStart;
                glm::vec4 const seen_from(from, lamp.range);
                std::array<std::uint64_t, 2> parts;
                std::memcpy(parts.data(), &seen_from, sizeof(parts));
                add(made_of, parts[0]);
                add(made_of, parts[1]);
                std::uint64_t still_made_of = made_of;
                add(still_made_of, static_cast<std::uint64_t>(side));
                resting.clear();
                moving.clear();
                for (Caster const& one : _casters) {
                    glm::vec3 const way = one.center - from;
                    float const ahead = way[axis] * sign, margin = one.radius * 1.5f;
                    if (ahead < -one.radius || glm::dot(way, way) > (lamp.range + one.radius) * (lamp.range + one.radius) || std::abs(way[(axis + 1) % 3]) > std::max(ahead, 0.0f) * 1.02f + margin
                        || std::abs(way[(axis + 2) % 3]) > std::max(ahead, 0.0f) * 1.02f + margin)
                        continue;
                    (one.still ? resting : moving).push_back(&one);
                    add(made_of, one.look);
                    if (one.still)
                        add(still_made_of, one.look);
                }
                if (row.made_of[static_cast<std::size_t>(side)] == made_of)
                    continue;
                if (!drawing && !_renderer.begin_lamp_shadows())
                    return;
                drawing = true;
                row.made_of[static_cast<std::size_t>(side)] = made_of;
                std::size_t const nth = static_cast<std::size_t>(side);
                std::uint64_t const under = std::exchange(row.under[nth], 0);
                RaylibRenderer::LampPart const moved = std::exchange(row.moved[nth], {});
                // Worth keeping what is still if it is the same as the last time, unlike around a
                // lamp that moves, and in place of one that no longer is of any use: else none would be.
                bool const settled = std::exchange(row.still_of[nth], still_made_of) == still_made_of;
                auto kept = std::ranges::find(_lamp_stills, still_made_of, &LampStill::made_of);
                bool const known = kept != _lamp_stills.end();
                if (!known)
                    kept = std::ranges::min_element(_lamp_stills, {}, &LampStill::used);
                if (moving.empty() || resting.empty() || (!known && (!settled || kept->used >= _frames_drawn))) {
                    _renderer.begin_lamp_side(rows[i], side, lamp.position, lamp.range);
                    draw_casters(resting);
                    draw_casters(moving);
                    continue;
                }
                int const place = static_cast<int>(kept - _lamp_stills.begin());
                _renderer.begin_lamp_side(rows[i], side, lamp.position, lamp.range, !known);
                // Still there but where something moved: only that is put back.
                if (known)
                    _renderer.put_lamp_side(place, rows[i], side, under == still_made_of ? moved : RaylibRenderer::whole_lamp_side());
                else {
                    draw_casters(resting);
                    kept->made_of = _renderer.keep_lamp_side(place, rows[i], side) ? still_made_of : 0;
                }
                kept->used = _frames_drawn + 1;
                RaylibRenderer::LampPart part = RaylibRenderer::lamp_part_of(side, moving.front()->center - from, moving.front()->radius);
                for (Caster const* one : moving) {
                    RaylibRenderer::LampPart const its = RaylibRenderer::lamp_part_of(side, one->center - from, one->radius);
                    part = { std::min(part.left, its.left), std::min(part.low, its.low), std::max(part.right, its.right), std::max(part.high, its.high) };
                }
                _renderer.keep_to_lamp_part(rows[i], side, part);
                draw_casters(moving);
                row.under[nth] = kept->made_of;
                row.moved[nth] = part;
            }
            lamp.shadow_row = rows[i];
        }
        if (drawing)
            _renderer.end_lamp_shadows();
    };

    // The 3D world as `view` sees it, into `target` (nullptr: the screen,
    // already cleared). The first call of the frame also renders the
    // shared shadow map (depth only, nothing outside the shadow area, no
    // floors — they only receive); shadows_only: only that. What's outside
    // the view's frustum is skipped. Cuboids and spheres without a
    // Material are drawn in batches, one instanced draw per look. Entities
    // with a custom Material are held back and drawn last, grouped by
    // shader, so the GPU switches programs once per shader rather than
    // once per entity.
    auto render_world = [&](CameraView const& view, std::size_t target_id, RenderTexture2D const* target,
        bool shadows_only) {
        // The ground point looked at: where infinite floors are recentered
        // and the shadow map is focused.
        Vector3 const camera_look_at{ view.target.x, 0.0f, view.target.z };
        // The shadow map's middle moves by steps: between two, still things keep
        // the same shadow to the pixel, and what the sun sees isn't sorted again.
        float const shadow_step = std::max(environment.shadow_area / 16.0f, 1.0f);
        Vector3 const shadow_focus{ std::round(view.target.x / shadow_step) * shadow_step, 0.0f,
            std::round(view.target.z / shadow_step) * shadow_step };

        SceneUniforms scene = base_scene;
        scene.view_position = to_vector3(view.eye);
        draw_lamp_shadows(view);
        scene.lamp_shadow_map = _renderer.lamp_shadow_map();
        int const view_shadow_light = select_lights(scene, view.target);
        Frustum const frustum(view);

        struct CustomDraw {
            std::size_t shader;
            int kind; // 0 plane, 1 cuboid, 2 sphere, 3 mesh
            ecs::entity entity;
        };
        std::vector<CustomDraw> custom_draws;

        auto draw_plane = [&](components3d::Plane const& plane, ecs::GlobalTransform const& global,
            components3d::Material const* material) {
            Vec3 const pos = global.get_position();
            // Infinite: recentered under what the camera looks at. The
            // checkerboard is computed in world space, so it doesn't move
            // with it.
            Vector3 const center = plane.infinite
                ? Vector3{ camera_look_at.x, pos.z, camera_look_at.z }
                : Vector3{ pos.x, pos.z, pos.y };
            Matrix const transform = MatrixMultiply(
                MatrixScale(plane.size.x, 1.0f, plane.size.y),
                MatrixTranslate(center.x, center.y, center.z));
            _renderer.draw_plane(transform, to_raylib_color(plane.color),
                to_raylib_color(plane.checker_color), plane.tile_size, plane.specular, material, plane.surface);
        };
        auto draw_cuboid = [&](components3d::Cuboid const& cuboid, ecs::GlobalTransform const& global,
            components3d::Material const* material) {
            _renderer.draw_cube(raylib_cuboid_matrix(global, cuboid), to_raylib_color(cuboid.color), cuboid.specular, material, cuboid.surface);
        };
        auto sphere_radius = [](components3d::Sphere3D const& sphere, ecs::GlobalTransform const& global) {
            Vec3 const scale = global.get_scale();
            return sphere.radius * (scale.x + scale.y + scale.z) / 3.0f;
        };
        // As large as the screen shows it.
        auto ball_detail = [&](glm::vec3 center, float radius) {
            float const away = std::max(glm::distance(center, view.eye) - radius, view.near_plane);
            return RaylibRenderer::ball_detail(radius / away * view.height * 0.5f / std::tan(glm::radians(view.fov) * 0.5f));
        };
        auto draw_sphere = [&](components3d::Sphere3D const& sphere, ecs::GlobalTransform const& global,
            components3d::Material const* material) {
            // Resting on the entity's position, lifted along its own up
            // axis — like a Cuboid, it turns around its base, so a rolling
            // ball (whose physics offset turns with it) stays put.
            float const radius = sphere_radius(sphere, global);
            glm::vec3 const up = glm::normalize(glm::vec3(global.matrix[2]));
            Vec3 const pos = global.get_position() + up * radius;
            _renderer.draw_sphere({ pos.x, pos.z, pos.y }, radius, to_raylib_color(sphere.color), sphere.specular, material,
                ball_detail({ pos.x, pos.z, pos.y }, radius));
        };
        auto pose_of = [&](ecs::entity entity) -> components3d::Pose const* {
            auto &pose = sys_con.get<components3d::Pose>(entity);
            return pose ? &*pose : nullptr;
        };
        auto colors_of = [&](ecs::entity entity) -> components3d::MaterialColors const* {
            auto &colors = sys_con.get<components3d::MaterialColors>(entity);
            return colors ? &*colors : nullptr;
        };
        auto draw_mesh = [&](ecs::entity entity, components3d::MeshRenderer const& mesh, ecs::GlobalTransform const& global,
            components3d::Material const* material) {
            int clip = -1;
            float time = 0.0f;
            bool looping = true;
            if (auto &anim = sys_con.get<components3d::SkeletalAnimation>(entity)) {
                clip = anim->clip;
                time = anim->time;
                looping = anim->looping;
            }
            _renderer.draw_model(mesh.model, raylib_mesh_matrix(global, mesh),
                to_raylib_color(mesh.tint), clip, time, looping, mesh.specular, material, pose_of(entity), colors_of(entity));
        };

        auto draw_world = [&](bool shadow_pass) {
            // Shadow pass: skip what's outside the shadow area anyway. All boxes in
            // one batch: a shadow has no look.
            float const shadow_reach = environment.shadow_area * 0.75f;
            auto outside_shadow_area = [&](Vec3 const& pos) {
                float const dx = pos.x - shadow_focus.x;
                float const dz = pos.y - shadow_focus.z;
                return dx * dx + dz * dz > shadow_reach * shadow_reach;
            };
            auto defer = [&](ecs::entity entity, components3d::Material const* material, int kind) {
                if (shadow_pass || material == nullptr)
                    return false;
                custom_draws.push_back({ material->shader.value(), kind, entity });
                return true;
            };

            // Shadow pass: inside the shadow area; otherwise: in the view.
            auto skipped = [&](Vec3 const& gameplay_position, glm::vec3 center, float radius) {
                return shadow_pass ? outside_shadow_area(gameplay_position) : !frustum.sees_sphere(center, radius);
            };

            // First what hides the rest: the boxes of the static chunks,
            // whose bounds are tested once, against the view or the shadow area.
            // shortcut: neither Cuboids nor models hide anything, add them when a game's walls are made of those.
            glm::mat4 const to_clip = to_glm_matrix(MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection()));
            int const cells_high = shadow_pass ? kHiddenCells
                : static_cast<int>(static_cast<float>(kHiddenCells) * view.height / std::max(view.width, 1.0f));
            InView& in_view = shadow_pass ? _in_sun : _in_view;
            HiddenBoxes& hidden = in_view.hidden;
            _chunks_around.clear();
            std::uint64_t made_for = 14695981039346656037ull;
            for (auto [entity, chunk] : sys_con.query<components3d::CuboidChunk>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (chunk.boxes().empty() || !is_visible(entity) || !global)
                    continue;
                RenderSphere const bounds = chunk_render_bounds(*global, chunk);
                if (shadow_pass) {
                    float const dx = bounds.center.x - shadow_focus.x;
                    float const dz = bounds.center.z - shadow_focus.z;
                    float const reach = shadow_reach + bounds.radius;
                    if (dx * dx + dz * dz > reach * reach)
                        continue;
                } else if (!frustum.sees_sphere(bounds.center, bounds.radius)) {
                    continue;
                }
                std::size_t const id = static_cast<std::size_t>(entity);
                if (id >= _chunk_boxes.size())
                    _chunk_boxes.resize(id + 1);
                if (!_chunk_boxes[id])
                    _chunk_boxes[id] = std::make_unique<ChunkBoxes>();
                ChunkBoxes& ready = *_chunk_boxes[id];
                ready.last_drawn = _frames_drawn;
                if (ready.revision != chunk.revision() || ready.placement != global->matrix) {
                    ready.revision = chunk.revision();
                    ready.placement = global->matrix;
                    ready.made = ++_chunks_made;
                    ready.looks.clear();
                    ready.walls.clear();
                    glm::mat4 const placement = entity_render_matrix(*global);
                    ready.around = box_between(placement, swap_yz(chunk.low()), swap_yz(chunk.high()));
                    for (components3d::CuboidChunk::Box const& box : chunk.boxes()) {
                        std::uint64_t const key = batch_key(to_raylib_color(box.color), box.specular, box.surface);
                        auto look = std::ranges::find(ready.looks, key, &decltype(ready.looks)::value_type::first);
                        if (look == ready.looks.end())
                            look = ready.looks.insert(look, { key, {} });
                        glm::mat4 const placed = chunk_box_render_matrix(placement, box);
                        look->second.push_back(to_raylib_matrix(placed));
                        if (box.color.a() >= 1.0f)
                            ready.walls.push_back(placed);
                    }
                }
                bool const hides = !sys_con.get<components3d::NotOccluding>(entity);
                _chunks_around.push_back({ (to_clip * glm::vec4(bounds.center, 1.0f)).z, &ready, hides });
                made_for = (made_for ^ (ready.made * 2 + (hides ? 1 : 0))) * 1099511628211ull;
            }
            if (in_view.to_clip != to_clip || in_view.made_for != made_for) {
                in_view.to_clip = to_clip;
                in_view.made_for = made_for;
                in_view.chunks = _chunks_around;
                hidden.begin(to_clip, kHiddenCells, cells_high);
                // Nearest first: most of the others are hidden by then, and hide
                // nothing more.
                std::ranges::sort(in_view.chunks, {}, &InView::Chunk::away);
                std::erase_if(in_view.chunks, [&](InView::Chunk const& chunk) {
                    if (hidden.hides(chunk.boxes->around))
                        return true;
                    if (chunk.hides)
                        for (glm::mat4 const& wall : chunk.boxes->walls)
                            hidden.add(wall);
                    return false;
                });
                std::erase_if(in_view.chunks, [&](InView::Chunk const& chunk) { return hidden.hides(chunk.boxes->around); });
            }

            if (!shadow_pass) {
                for (auto [entity, plane] : sys_con.query<components3d::Plane>()) {
                    auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                    if (!is_visible(entity) || !global)
                        continue;
                    glm::vec3 const half{ plane.size.x * 0.5f, 0.1f, plane.size.y * 0.5f };
                    glm::vec3 const middle = swap_yz(global->get_position());
                    if (!plane.infinite && hidden.hides(box_between(glm::mat4(1.0f), middle - half, middle + half)))
                        continue;
                    components3d::Material const* material = material_of(entity);
                    if (!defer(entity, material, 0))
                        draw_plane(plane, *global, material);
                }
            }
            for (auto [entity, cuboid] : sys_con.query<components3d::Cuboid>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global)
                    continue;
                glm::mat4 const box = cuboid_render_matrix(*global, cuboid);
                float const radius = 0.5f * (glm::length(glm::vec3(box[0])) + glm::length(glm::vec3(box[1]))
                    + glm::length(glm::vec3(box[2])));
                if (skipped(global->get_position(), glm::vec3(box[3]), radius) || hidden.hides(box))
                    continue;
                components3d::Material const* material = material_of(entity);
                if (!defer(entity, material, 1))
                    _cube_batches[shadow_pass ? 0 : batch_key(to_raylib_color(cuboid.color), cuboid.specular, cuboid.surface)].push_back(to_raylib_matrix(box));
            }
            _reliefs.clear();
            for (auto [entity, relief] : sys_con.query<components3d::Relief>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (relief.corners.empty() || !is_visible(entity) || !global)
                    continue;
                ReliefMesh& ready = _relief_meshes[static_cast<std::size_t>(entity)];
                ready.last_drawn = _frames_drawn;
                if (ready.mesh.vaoId == 0 || ready.revision != relief.revision)
                    load_relief(ready, relief);
                glm::mat4 const placement = entity_render_matrix(*global);
                glm::vec3 const center(placement * glm::vec4((ready.low + ready.high) * 0.5f, 1.0f));
                float const scale = std::max({ glm::length(glm::vec3(placement[0])), glm::length(glm::vec3(placement[1])), glm::length(glm::vec3(placement[2])) });
                float const radius = 0.5f * glm::length(ready.high - ready.low) * scale;
                if (shadow_pass ? glm::length(glm::vec2(center.x - shadow_focus.x, center.z - shadow_focus.z)) > shadow_reach + radius
                                : !frustum.sees_sphere(center, radius) || hidden.hides(box_between(placement, ready.low, ready.high)))
                    continue;
                _reliefs.push_back({ glm::distance(center, view.eye) - radius, entity, &ready, placement });
                made_for = (made_for ^ (static_cast<std::uint64_t>(entity) * 31 + relief.revision)) * 1099511628211ull;
                for (int i = 0; i < 16; ++i)
                    made_for = (made_for ^ std::hash<float>{}(placement[i / 4][i % 4])) * 1099511628211ull;
            }
            // The nearest first: they hide the others.
            std::ranges::sort(_reliefs, {}, &ReliefInView::away);
            auto draw_reliefs = [&] {
                for (ReliefInView const& one : _reliefs) {
                    components3d::Relief const& relief = *sys_con.get<components3d::Relief>(one.entity);
                    _renderer.draw_relief(one.ready->mesh, to_raylib_matrix(one.placement), to_raylib_color(relief.color), relief.specular, relief.surface);
                }
            };
            // Static chunks: those in view, less what the others hide.
            // In the shadow pass, apart: see draw_still below.
            _still_cubes.clear();
            for (InView::Chunk const& chunk : in_view.chunks) {
                for (auto const& [key, matrices] : chunk.boxes->looks) {
                    std::vector<Matrix>& batch = shadow_pass ? _still_cubes : _cube_batches[key];
                    batch.insert(batch.end(), matrices.begin(), matrices.end());
                }
            }
            std::uint64_t made_for_still = made_for;
            for (auto [entity, sphere] : sys_con.query<components3d::Sphere3D>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global)
                    continue;
                float const radius = sphere_render_radius(sphere, *global);
                glm::vec3 const center = sphere_render_center(sphere, *global);
                if (skipped(global->get_position(), center, radius)
                    || hidden.hides(box_between(glm::mat4(1.0f), center - radius, center + radius)))
                    continue;
                components3d::Material const* material = material_of(entity);
                if (!defer(entity, material, 2))
                    _sphere_batches[static_cast<std::size_t>(ball_detail(center, radius))][batch_key(to_raylib_color(sphere.color), sphere.specular)].push_back(
                        MatrixMultiply(MatrixScale(radius, radius, radius), MatrixTranslate(center.x, center.y, center.z)));
            }
            for (auto [entity, mesh] : sys_con.query<components3d::MeshRenderer>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || (shadow_pass && !mesh.shadow))
                    continue;
                if (mesh.draw_distance > 0.0f && glm::distance(swap_yz(global->get_position()), view.eye) > mesh.draw_distance)
                    continue;
                glm::vec3 low;
                glm::vec3 high;
                glm::mat4 const placement = mesh_render_matrix(*global, mesh);
                if (_renderer.model_bounds(mesh.model, low, high)) {
                    float const scale = std::max({ glm::length(glm::vec3(placement[0])),
                        glm::length(glm::vec3(placement[1])), glm::length(glm::vec3(placement[2])) });
                    glm::vec3 const center(placement * glm::vec4((low + high) * 0.5f, 1.0f));
                    if (skipped(global->get_position(), center, 0.5f * glm::length(high - low) * scale))
                        continue;
                    // Bones may be out of the box of the model at rest: around
                    // them, and the flesh. A clip that only the renderer
                    // plays: no idea where they are.
                    components3d::Pose const* pose = pose_of(entity);
                    if (pose != nullptr && !pose->drawn.empty()) {
                        glm::vec3 const flesh(0.2f * glm::length(high - low));
                        low = high = glm::vec3(pose->drawn.front()[3]);
                        for (glm::mat4 const& bone : pose->drawn) {
                            low = glm::min(low, glm::vec3(bone[3]));
                            high = glm::max(high, glm::vec3(bone[3]));
                        }
                        low -= flesh;
                        high += flesh;
                    }
                    if ((pose != nullptr || !sys_con.get<components3d::SkeletalAnimation>(entity))
                        && hidden.hides(box_between(placement, low, high)))
                        continue;
                } else if (shadow_pass && outside_shadow_area(global->get_position())) {
                    continue;
                }
                components3d::Material const* material = material_of(entity);
                if (defer(entity, material, 3))
                    continue;
                // Its pose or its colors are its own: drawn alone.
                if (pose_of(entity) || colors_of(entity)) {
                    // Once what stays still is there.
                    if (shadow_pass)
                        _alone.push_back(entity);
                    else
                        draw_mesh(entity, mesh, *global, nullptr);
                    continue;
                }
                // Batched by model, drawn instanced below (robots: posed on
                // the GPU, no bone matrices sent per entity).
                RaylibRenderer::ModelInstance instance{ to_raylib_matrix(placement), to_raylib_color(mesh.tint), -1, 0.0f, true };
                if (auto &anim = sys_con.get<components3d::SkeletalAnimation>(entity)) {
                    instance.clip = anim->clip;
                    instance.time = anim->time;
                    instance.looping = anim->looping;
                }
                if (shadow_pass && instance.clip < 0) {
                    // Where it was half a second ago: still. Moved, it is drawn
                    // each time, and what was kept with it is made again.
                    Resting& resting = _resting[static_cast<std::size_t>(entity)];
                    if (resting.model != mesh.model.value() || resting.placement != placement)
                        resting = { mesh.model.value(), placement, _frames_drawn, _frames_drawn };
                    resting.seen = _frames_drawn;
                    if (_frames_drawn - resting.since >= 30) {
                        made_for_still = (made_for_still ^ (static_cast<std::uint64_t>(entity) * 31 + mesh.model.value())) * 1099511628211ull;
                        made_for_still = (made_for_still ^ resting.since) * 1099511628211ull;
                        _still_models[mesh.model.value()].push_back(instance);
                        continue;
                    }
                }
                std::uint32_t specular_bits = 0;
                std::memcpy(&specular_bits, &mesh.specular, sizeof(specular_bits));
                _model_batches[{ mesh.model.value(), specular_bits }].push_back(instance);
            }

            // The batches: one instanced draw each (one by one for a
            // single item, or without instanced shaders).
            auto flush = [&](BatchMap& batches, bool cubes, int detail = 0) {
                for (auto& [key, matrices] : batches) {
                    if (matrices.empty())
                        continue;
                    ::Color const color{ static_cast<unsigned char>(key >> 56), static_cast<unsigned char>(key >> 48),
                        static_cast<unsigned char>(key >> 40), static_cast<unsigned char>(key >> 32) };
                    std::uint32_t const specular_bits = static_cast<std::uint32_t>(key) & ~15u;
                    auto const surface = static_cast<components3d::Surface>(key & 15u);
                    float specular = 0.0f;
                    std::memcpy(&specular, &specular_bits, sizeof(specular));
                    int const count = static_cast<int>(matrices.size());
                    bool const instanced = count > 1 && (cubes
                        ? _renderer.draw_cubes_instanced(matrices.data(), count, color, specular, surface)
                        : _renderer.draw_spheres_instanced(matrices.data(), count, color, specular, detail));
                    if (!instanced) {
                        for (Matrix const& m : matrices) {
                            if (cubes)
                                _renderer.draw_cube(m, color, specular, nullptr, surface);
                            else
                                _renderer.draw_sphere({ m.m12, m.m13, m.m14 }, m.m0, color, specular, nullptr, detail);
                        }
                    }
                    matrices.clear();
                }
                // Looks come and go (a color fading out): don't keep them all.
                if (batches.size() > 256)
                    batches.clear();
            };
            // Their depth first: no pixel of what is behind another is then
            // lit for nothing, which is what costs the most. Not the ones
            // drawn alone: that shader doesn't give the same depth to the bit.
            if (!shadow_pass) {
                _solid_cubes.clear();
                for (auto const& [key, matrices] : _cube_batches)
                    if (matrices.size() > 1 && ((key >> 32) & 255u) == 255u)
                        _solid_cubes.insert(_solid_cubes.end(), matrices.begin(), matrices.end());
                _renderer.draw_cubes_depth(_solid_cubes.data(), static_cast<int>(_solid_cubes.size()));
            }
            auto draw_models = [&](AssetId model, std::vector<RaylibRenderer::ModelInstance>& instances, float specular) {
                if (instances.empty())
                    return;
                int const count = static_cast<int>(instances.size());
                if (count < 2 || !_renderer.draw_models_instanced(model, instances.data(), count, specular)) {
                    for (RaylibRenderer::ModelInstance const& instance : instances)
                        _renderer.draw_model(model, instance.transform, instance.tint, instance.clip, instance.time,
                            instance.looping, specular);
                }
                instances.clear();
            };
            if (shadow_pass) {
                // Most of the level doesn't move, nor does the sun: its shadows
                // are made once, then copied under those of what does.
                auto draw_still = [&] {
                    std::swap(_cube_batches[0], _still_cubes);
                    flush(_cube_batches, true);
                    draw_reliefs();
                    for (auto& [model, instances] : _still_models)
                        draw_models(AssetId(model), instances, 0.0f);
                };
                std::vector<Matrix> moving;
                std::swap(moving, _cube_batches[0]);
                if (!_still_made || _still_to_clip != to_clip || _still_for != made_for_still) {
                    bool const kept = _renderer.begin_still_shadows();
                    draw_still();
                    if (kept)
                        _renderer.end_still_shadows();
                    _still_made = kept;
                    _still_to_clip = to_clip;
                    _still_for = made_for_still;
                }
                if (_still_made)
                    _renderer.put_still_shadows();
                for (auto& [model, instances] : _still_models)
                    instances.clear();
                _cube_batches[0] = std::move(moving);
                std::erase_if(_resting, [&](auto const& one) { return _frames_drawn - one.second.seen > 600; });
            }
            // What isn't see-through, from the closest: it hides the rest, and what
            // the boxes behind it would cost.
            if (!shadow_pass)
                for (auto& [key, instances] : _model_batches) {
                    if (std::ranges::any_of(instances, [](auto const& one) { return one.tint.a < 255; }))
                        continue;
                    auto const away = [&view](RaylibRenderer::ModelInstance const& one) {
                        glm::vec3 const to = glm::vec3(one.transform.m12, one.transform.m13, one.transform.m14) - view.eye;
                        return glm::dot(to, to);
                    };
                    std::ranges::sort(instances, {}, away);
                    float specular = 0.0f;
                    std::memcpy(&specular, &key.second, sizeof(specular));
                    draw_models(AssetId(key.first), instances, specular);
                }
            if (!shadow_pass)
                draw_reliefs();
            flush(_cube_batches, true);
            for (int detail = 0; detail < RaylibRenderer::kBallDetails; ++detail)
                flush(_sphere_batches[static_cast<std::size_t>(detail)], false, detail);
            for (ecs::entity const entity : _alone)
                draw_mesh(entity, *sys_con.get<components3d::MeshRenderer>(entity), *sys_con.get<ecs::GlobalTransform>(entity), nullptr);
            _alone.clear();
            for (auto& [key, instances] : _model_batches) {
                float specular = 0.0f;
                std::memcpy(&specular, &key.second, sizeof(specular));
                draw_models(AssetId(key.first), instances, specular);
            }
            if (_model_batches.size() > 256)
                _model_batches.clear();
        };

        // Billboards into the shadow map, turned as `view` sees them (so a
        // shadow matches the panel seen), cut out where they're mostly
        // transparent.
        auto cast_billboard_shadows = [&]() {
            if (!_renderer.begin_shadow_cutout())
                return;
            float const shadow_reach = environment.shadow_area * 0.75f;
            rlDisableBackfaceCulling();
            for (auto [entity, billboard] : sys_con.query<components3d::Billboard>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!billboard.cast_shadows || !is_visible(entity) || !global || billboard.tint.a() < 0.5f)
                    continue;
                Vec3 const pos = global->get_position();
                float const dx = pos.x - shadow_focus.x;
                float const dz = pos.y - shadow_focus.z;
                if (dx * dx + dz * dz > shadow_reach * shadow_reach)
                    continue;
                unsigned int texture_id = rlGetTextureIdDefault();
                if (billboard.texture.value() != 0) {
                    Texture2D const* texture = _renderer.get_texture(billboard.texture);
                    if (texture == nullptr || billboard.texture.value() == target_id)
                        continue;
                    texture_id = texture->id;
                }
                Panel const panel = billboard_panel(billboard, *global, view);
                ::Color const c = to_raylib_color(billboard.tint);
                rlSetTexture(texture_id);
                rlBegin(RL_QUADS);
                rlColor4ub(c.r, c.g, c.b, c.a);
                push_quad(panel.top_left, panel.across, panel.down, 0.0f, 0.0f, 1.0f, 1.0f);
                rlEnd();
                rlSetTexture(0);
            }
            _renderer.end_shadow_cutout();
            rlEnableBackfaceCulling();
        };

        if (!shared_shadows.done) {
            shared_shadows.done = true;
            if (environment.shadows && shadow_light >= 0
                && _renderer.begin_shadow_pass(shadow_focus,
                    all_lights[static_cast<std::size_t>(shadow_light)].direction, environment.shadow_area)) {
                draw_world(true);
                cast_billboard_shadows();
                SceneUniforms rendered;
                _renderer.end_shadow_pass(rendered, 0);
                shared_shadows.real = true;
                shared_shadows.light_view_projection = rendered.light_view_projection;
                shared_shadows.shadow_map = rendered.shadow_map;
                shared_shadows.shadow_texel = rendered.shadow_texel;
                shared_shadows.shadow_world_texel = rendered.shadow_world_texel;
            }
        }
        if (shadows_only)
            return;
        bool const real_shadows = shared_shadows.real && view_shadow_light >= 0;
        if (real_shadows) {
            scene.shadow_light = view_shadow_light;
            scene.light_view_projection = shared_shadows.light_view_projection;
            scene.shadow_map = shared_shadows.shadow_map;
            scene.shadow_texel = shared_shadows.shadow_texel;
            scene.shadow_world_texel = shared_shadows.shadow_world_texel;
        }
        _renderer.set_scene(scene);
        _renderer.set_current_target(AssetId(target_id));

        if (target != nullptr) {
            BeginTextureMode(*target);
            ClearBackground(clear_color);
        } else {
            _renderer.effects().draw_sky(environment, scene, view);
        }
        rlSetClipPlanes(view.near_plane, view.far_plane);
        BeginMode3D(to_raylib_camera(view));
        if (target != nullptr) {
            // Upside down, so the target's texture comes out the same way
            // up as one loaded from a file (row 0 at the top) and can be
            // mapped onto a mesh or drawn as a Sprite like any texture.
            // That flips the triangles' winding: cull the other side.
            rlSetMatrixProjection(MatrixMultiply(rlGetMatrixProjection(), MatrixScale(1.0f, -1.0f, 1.0f)));
            rlSetCullFace(RL_CULL_FACE_FRONT);
        }
        draw_world(false);

        std::stable_sort(custom_draws.begin(), custom_draws.end(),
            [](CustomDraw const& a, CustomDraw const& b) { return a.shader < b.shader; });
        for (CustomDraw const& draw : custom_draws) {
            auto &global = sys_con.get<ecs::GlobalTransform>(draw.entity);
            components3d::Material const* material = material_of(draw.entity);
            if (!global || material == nullptr)
                continue;
            switch (draw.kind) {
                case 0: if (auto &c = sys_con.get<components3d::Plane>(draw.entity)) draw_plane(*c, *global, material); break;
                case 1: if (auto &c = sys_con.get<components3d::Cuboid>(draw.entity)) draw_cuboid(*c, *global, material); break;
                case 2: if (auto &c = sys_con.get<components3d::Sphere3D>(draw.entity)) draw_sphere(*c, *global, material); break;
                case 3: if (auto &c = sys_con.get<components3d::MeshRenderer>(draw.entity)) draw_mesh(draw.entity, *c, *global, material); break;
                default: break;
            }
        }

        // Blob shadows under anything off the ground — only a stand-in for
        // when real shadows aren't being rendered, the sun's nor a lamp's.
        // Only those whose disc is in view.
        if (!real_shadows && shadow_lamps.empty()) {
            auto blob = [&](Vec3 const& pos, float radius) {
                // The disc is at most 1.6 x radius wide, see draw_ground_shadow.
                if (frustum.sees_sphere({ pos.x, 0.05f, pos.y }, radius * 1.6f))
                    draw_ground_shadow(pos, radius);
            };
            for (auto [entity, cuboid] : sys_con.query<components3d::Cuboid>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || global->get_position().z <= 0.5f)
                    continue;
                Vec3 const scale = global->get_scale();
                blob(global->get_position(), std::max(cuboid.size.x * scale.x, cuboid.size.z * scale.y) * 0.6f);
            }
            for (auto [entity, sphere] : sys_con.query<components3d::Sphere3D>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || global->get_position().z <= 0.5f)
                    continue;
                blob(global->get_position(), sphere_radius(sphere, *global));
            }
            for (auto [entity, mesh] : sys_con.query<components3d::MeshRenderer>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || global->get_position().z <= 0.5f)
                    continue;
                Vec3 const scale = global->get_scale();
                blob(global->get_position(), _renderer.model_radius(mesh.model) * mesh.scale * std::max(scale.x, scale.y));
            }
        }

        draw_billboards(view, target_id);

        for (auto [entity, mesh, highlight] : sys_con.query<components3d::MeshRenderer, components3d::Highlight>()) {
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!is_visible(entity) || !global || highlight.color.a() <= 0.0f)
                continue;
            auto &anim = sys_con.get<components3d::SkeletalAnimation>(entity);
            _renderer.draw_highlight(mesh.model, raylib_mesh_matrix(*global, mesh), highlight.color, anim ? anim->clip : -1, anim ? anim->time : 0.0f,
                !anim || anim->looping, pose_of(entity));
        }

        EndMode3D();
        rlSetClipPlanes(RL_CULL_DISTANCE_NEAR, RL_CULL_DISTANCE_FAR);
        if (target != nullptr) {
            rlSetCullFace(RL_CULL_FACE_BACK);
            EndTextureMode();
        }
        _renderer.set_current_target(AssetId(0));
    };

    // Once for the screen and the render targets. By layer, and in one by
    // kind: a background sprite ends up behind the shapes.
    _drawn_2d.clear();
    collect_2d<components2d::Sprite>(sys_con, Drawn2D::Kind::Sprite, _drawn_2d);
    collect_2d<components2d::Rect>(sys_con, Drawn2D::Kind::Rect, _drawn_2d);
    collect_2d<components2d::Circle>(sys_con, Drawn2D::Kind::Circle, _drawn_2d);
    collect_2d<components2d::Text>(sys_con, Drawn2D::Kind::Text, _drawn_2d);
    sort_2d(_drawn_2d);

    // The 2D components drawn into `target_id` (0: the screen). `view`: the
    // 3D view WorldAnchors project through (none: they're placed as usual).
    // `camera2d`: the 2D world camera, when there is one (screen only).
    auto draw_2d = [&](std::size_t target_id, CameraView const* view, ::Camera2D const* camera2d) {
        bool const world_2d = camera2d != nullptr;
        Vector2 const camera_target = world_2d ? camera2d->target : Vector2{ 0.0f, 0.0f };

        auto place = [&](ecs::entity entity, ecs::GlobalTransform const& global) -> std::optional<Placement2D> {
            if (!is_visible(entity))
                return std::nullopt;
            auto &canvas = sys_con.get<components2d::CanvasTarget>(entity);
            if ((canvas ? canvas->target.value() : 0) != target_id)
                return std::nullopt;

            Vector2 const scale = to_raylib_scale2d(global);
            auto &anchor = sys_con.get<components2d::WorldAnchor>(entity);
#ifdef SOLYPENGINE_EDITOR_TOOLS
            if (anchor && target_id == 0 && frame_2d)
                return std::nullopt;
#endif
            if (anchor && view != nullptr && view->active) {
                glm::vec3 const world_point = global.get_position() + anchor->world_offset;
                std::optional<ScreenPoint> const point = view->world_to_screen(world_point);
                if (!point || (anchor->max_distance > 0.0f && point->distance > anchor->max_distance))
                    return std::nullopt;
                if (anchor->occluded && !_occluders.in_sight(view->eye_position(), world_point, { static_cast<std::size_t>(entity) }))
                    return std::nullopt;
                float factor = 1.0f;
                if (anchor->reference_distance > 0.0f)
                    factor = std::clamp(anchor->reference_distance / std::max(point->distance, 1e-3f),
                        anchor->min_scale, anchor->max_scale);
                return Placement2D{
                    { point->position.x + anchor->screen_offset.x * factor, point->position.y + anchor->screen_offset.y * factor },
                    { scale.x * factor, scale.y * factor },
                    0.0f };
            }

            Vector2 const world_pos = { global.matrix[3][0], global.matrix[3][1] };
            return Placement2D{
                apply_parallax(world_pos, global.matrix[3][2], camera_target, world_2d),
                scale,
                to_raylib_rotation_degrees(global) };
        };

        if (world_2d) {
            BeginMode2D(*camera2d);
        }

        // --- Sprites --- (2D world pass with a Camera2D, screen-space
        // overlay on top of the 3D world with a 3D camera, plain screen
        // space otherwise — world_2d is only true in the first case)
        auto draw_sprite = [&](ecs::entity entity, Placement2D const& at) {
            components2d::Sprite const& sprite = *sys_con.get<components2d::Sprite>(entity);
            // Not the target being drawn into: it can't be read meanwhile.
            if (sprite.texture.value() == target_id)
                return;

            bool const sized = sprite.size.x > 0.0f && sprite.size.y > 0.0f;
            const Texture2D* tex = sized ? _renderer.get_smooth_texture(sprite.texture) : _renderer.get_texture(sprite.texture);
            if (!tex) return;

            ::Color tint = Fade(to_raylib_color(sprite.tint), sprite.tint.a() * opacity_of(entity));

            // A SpriteFrame (set directly, or driven by SpriteAnimationSystem)
            // picks out a sub-rectangle of the texture instead of the whole
            // thing — lets one texture double as a sprite sheet.
            auto &frame = sys_con.get<components2d::SpriteFrame>(entity);
            Rectangle source = (frame && frame->size.x > 0.0f && frame->size.y > 0.0f)
                ? Rectangle{ frame->offset.x, frame->offset.y, frame->size.x, frame->size.y }
                : Rectangle{ 0.0f, 0.0f, (float)tex->width, (float)tex->height };

            // DrawTextureEx has no origin param (it always pivots on pos), so
            // go through DrawTexturePro to honor sprite.origin as the
            // rotation/position pivot, scaled the same as the sprite itself.
            glm::vec2 const size = sized ? sprite.size : glm::vec2(source.width, source.height);
            Rectangle dest = { at.position.x, at.position.y, size.x * at.scale.x, size.y * at.scale.y };
            Vector2 origin = { sprite.origin.x * at.scale.x, sprite.origin.y * at.scale.y };

            DrawTexturePro(*tex, source, dest, origin, at.rotation, tint);
        };

        // --- Rects ---
        auto draw_rect = [&](ecs::entity entity, Placement2D const& at) {
            components2d::Rect const& rect = *sys_con.get<components2d::Rect>(entity);
            // pos is the rect's center (like Circle, below) so rotation has a
            // sensible pivot — origin is the offset from rec.x/y to that pivot.
            Rectangle rec = { at.position.x, at.position.y, rect.size.x * at.scale.x, rect.size.y * at.scale.y };
            Vector2 origin = { rec.width / 2.0f, rec.height / 2.0f };

            if (auto &style = sys_con.get<components2d::RectStyle>(entity)) {
                draw_styled_rect(at.position, { rec.width, rec.height }, at.rotation, rect.color, *style, (at.scale.x + at.scale.y) * 0.5f, opacity_of(entity));
                return;
            }
            DrawRectanglePro(rec, origin, at.rotation, Fade(to_raylib_color(rect.color), rect.color.a() * opacity_of(entity)));
        };

        // --- Circles ---
        auto draw_circle = [&](ecs::entity entity, Placement2D const& at) {
            components2d::Circle const& circle = *sys_con.get<components2d::Circle>(entity);
            // A circle stays a circle under non-uniform scale only by
            // averaging the two axes — no rotation either, it'd be invisible
            // on a plain fill.
            DrawCircleV(at.position, circle.radius * (at.scale.x + at.scale.y) * 0.5f,
                Fade(to_raylib_color(circle.color), circle.color.a() * opacity_of(entity)));
        };

        // --- Text --- (same placement rules as the Sprites/Rects/Circles
        // above: in the 2D world with a Camera2D, screen-space otherwise)
        auto draw_text = [&](ecs::entity entity, Placement2D const& at) {
            components2d::Text const& text = *sys_con.get<components2d::Text>(entity);
            // A handle struct (texture id + glyph table pointers) — cheap to copy.
            Font const* custom_font = _renderer.get_font(text.font);
            Font const font = custom_font ? *custom_font : GetFontDefault();
            float const font_size = text.size * at.scale.y;

            float const spacing = RaylibRenderer::kTextSpacing * at.scale.y;
            ::Color const color = Fade(to_raylib_color(text.color), text.color.a() * opacity_of(entity));

            // Line by line, as raylib would, but each aligned on its own.
            float down = 0.0f;
            for (std::size_t start = 0;;) {
                std::size_t const end = text.content.find('\n', start);
                std::string const line = text.content.substr(start, end == std::string::npos ? end : end - start);
                // Alignment as DrawTextPro's origin (the point of the text that
                // lands on pos), so rotation pivots around that same point.
                Vector2 origin{ 0.0f, -down };
                if (text.align != components2d::Text::Align::Left) {
                    float const width = MeasureTextEx(font, line.c_str(), font_size, spacing).x;
                    origin.x = text.align == components2d::Text::Align::Center ? width * 0.5f : width;
                }
                // Letters between two pixels are blurred.
                if (!world_2d && at.rotation == 0.0f) {
                    origin.x = at.position.x - std::round(at.position.x - origin.x);
                    origin.y = at.position.y - std::round(at.position.y - origin.y);
                }
                // DrawTextPro (unlike DrawTextEx/DrawText) supports rotation.
                DrawTextPro(font, line.c_str(), at.position, origin, at.rotation, font_size, spacing, color);
                if (end == std::string::npos)
                    break;
                start = end + 1;
                down += font_size + kLineGap * at.scale.y;
            }
        };

        // One rectangle after another (components2d::Clip), in the pixels of
        // what is drawn into.
        std::optional<components2d::Clip> clip;
        auto const clip_to = [&](std::optional<components2d::Clip> const& wanted) {
            if (wanted.has_value() == clip.has_value() && (!wanted || (wanted->position == clip->position && wanted->size == clip->size)))
                return;
            rlDrawRenderBatchActive();
            if (clip && !wanted)
                rlDisableScissorTest();
            else if (wanted) {
                glm::vec2 low = wanted->position;
                glm::vec2 high = low + wanted->size;
#ifdef SOLYPENGINE_EDITOR_TOOLS
                if (target_id == 0 && frame_2d) {
                    float const zoom = frame_2d->z / static_cast<float>(std::max(GetScreenWidth(), 1));
                    low = glm::vec2(frame_2d->x, frame_2d->y) + low * zoom;
                    high = glm::vec2(frame_2d->x, frame_2d->y) + high * zoom;
                }
#endif
                int const left = static_cast<int>(std::floor(low.x));
                int const top = static_cast<int>(std::floor(low.y));
                int const width = std::max(static_cast<int>(std::ceil(high.x)) - left, 0);
                int const height = std::max(static_cast<int>(std::ceil(high.y)) - top, 0);
                rlEnableScissorTest();
                // OpenGL counts from the bottom; a target is drawn upside down.
                rlScissor(left, target_id == 0 ? GetRenderHeight() - top - height : top, width, height);
            }
            clip = wanted;
        };

        for (Drawn2D const& drawn : _drawn_2d) {
            auto &global = sys_con.get<ecs::GlobalTransform>(drawn.entity);
            std::optional<Placement2D> const at = global ? place(drawn.entity, *global) : std::nullopt;
            if (!at)
                continue;
            clip_to(sys_con.get<components2d::Clip>(drawn.entity));
            switch (drawn.kind) {
                case Drawn2D::Kind::Sprite: draw_sprite(drawn.entity, *at); break;
                case Drawn2D::Kind::Rect: draw_rect(drawn.entity, *at); break;
                case Drawn2D::Kind::Circle: draw_circle(drawn.entity, *at); break;
                case Drawn2D::Kind::Text: draw_text(drawn.entity, *at); break;
            }
        }

        clip_to(std::nullopt);

        // After Text too: with a Camera2D, text lives in that same 2D world.
        if (world_2d) {
            EndMode2D();
        }
    };

    // --- What hides what --- (WorldAnchors below, and game systems
    // through the resource: picking)
    if (auto occluders = sys_con.resource<SceneOccluders>(); occluders.is_valid())
        _occluders.wanted = occluders->wanted;
    bool hides_what = _occluders.wanted;
    for (auto [entity, anchor] : sys_con.query<components2d::WorldAnchor>())
        hides_what = hides_what || anchor.occluded;
    if (!hides_what)
        _occluders.clear();
    else collect_occluders(sys_con, _occluders, [this](AssetId model, glm::vec3& low, glm::vec3& high) {
        return _renderer.model_bounds(model, low, high);
    }, &_occluder_cache);

    // --- The screen's camera --- First active components3d::Camera
    // without a target wins, same "first active one found, fall back if
    // none" convention as Camera2D above. When one is active, the 3D pass
    // draws the world, and every 2d component (Sprites/Rects/Circles/Text)
    // becomes a screen-space overlay drawn on top of it — HUD, menus —
    // since there's no 2D world camera to place them in anymore (a
    // WorldAnchor pins one to a 3D point). Found first: the shadow map
    // every view shares is rendered around what it looks at.
    CameraView screen_view;
    for (auto [entity, cam] : sys_con.query<components3d::Camera>())
    {
        if (!cam.active || cam.target.value() != 0) {
            continue;
        }
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }
        screen_view = camera_view(cam, *global,
            static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight()));
        break;
    }
#ifdef SOLYPENGINE_EDITOR_TOOLS
    if (tool_camera) {
        screen_view = *tool_camera;
        screen_view.active = true;
        screen_view.width = static_cast<float>(GetScreenWidth());
        screen_view.height = static_cast<float>(GetScreenHeight());
    }
#endif
    if (auto view_resource = sys_con.resource<CameraView>(); view_resource.is_valid()) {
        *view_resource.operator->().operator->() = screen_view;
    }
    if (screen_view.active) {
        render_world(screen_view, 0, nullptr, true);
    }

    // --- Render targets --- (before the screen, so what's shown of them
    // there is this frame's)
    // Cameras first: one per target (the first active one found).
    std::unordered_map<std::size_t, CameraView> target_views;
    for (auto [entity, cam] : sys_con.query<components3d::Camera>())
    {
        std::size_t const target_id = cam.target.value();
        if (!cam.active || target_id == 0 || target_views.count(target_id) != 0)
            continue;
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        RenderTexture2D const* target = _renderer.get_target(cam.target);
        if (!global || target == nullptr)
            continue;
        CameraView const view = camera_view(cam, *global,
            static_cast<float>(target->texture.width), static_cast<float>(target->texture.height));
        target_views.emplace(target_id, view);
        render_world(view, target_id, target, false);
    }

    // Then the 2D canvases, over their camera's picture if they have one.
    std::vector<std::size_t> canvases;
    for (auto [entity, canvas] : sys_con.query<components2d::CanvasTarget>())
    {
        std::size_t const target_id = canvas.target.value();
        if (target_id != 0 && std::find(canvases.begin(), canvases.end(), target_id) == canvases.end())
            canvases.push_back(target_id);
    }
    for (std::size_t const target_id : canvases)
    {
        RenderTexture2D const* target = _renderer.get_target(AssetId(target_id));
        if (target == nullptr)
            continue;
        auto view = target_views.find(target_id);
        BeginTextureMode(*target);
        if (view == target_views.end())
            ClearBackground(::BLANK);
        // Upside down for the same reason as the 3D pass into a target
        // (see render_world), with culling off rather than flipped: 2D
        // shapes don't all wind the same way.
        rlMatrixMode(RL_PROJECTION);
        rlLoadIdentity();
        rlOrtho(0.0, target->texture.width, 0.0, target->texture.height, 0.0, 1.0);
        rlMatrixMode(RL_MODELVIEW);
        rlLoadIdentity();
        rlDisableBackfaceCulling();
        draw_2d(target_id, view != target_views.end() ? &view->second : nullptr, nullptr);
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
        EndTextureMode();
    }

    // --- The screen ---
    ClearBackground(clear_color);

    if (screen_view.active) {
        bool const effects = _renderer.effects().begin(environment, clear_color, scale);
        render_world(screen_view, 0, nullptr, false);
        if (effects)
            _renderer.effects().finish(environment, screen_view);
    }

    // A Camera2D only drives a 2D world when no 3D camera took over.
    bool const world_2d = has_active_camera && !screen_view.active;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    if (frame_2d && !hide_2d) {
        BeginMode2D(::Camera2D{ .offset = { frame_2d->x, frame_2d->y }, .target = { 0.0f, 0.0f }, .rotation = 0.0f,
            .zoom = frame_2d->z / static_cast<float>(std::max(GetScreenWidth(), 1)) });
        draw_2d(0, nullptr, nullptr);
        EndMode2D();
    } else if (!hide_2d)
#endif
        draw_2d(0, screen_view.active ? &screen_view : nullptr, world_2d ? &camera : nullptr);

#ifdef SOLYPENGINE_EDITOR_TOOLS
    if (auto overlay = sys_con.resource<UiOverlay>(); overlay.is_valid())
        _renderer.draw_ui_overlay(*overlay.operator->().operator->());
#endif

    // Those of the chunks gone, or long out of sight.
    if (++_frames_drawn % 600 == 0) {
        std::erase_if(_relief_meshes, [this](auto const& one) {
            if (_frames_drawn - one.second.last_drawn <= 600)
                return false;
            UnloadMesh(one.second.mesh);
            return true;
        });
        for (std::unique_ptr<ChunkBoxes>& ready : _chunk_boxes)
            if (ready && _frames_drawn - ready->last_drawn > 600)
                ready.reset();
    }
    _card.stop();
    EndDrawing();

    // Handed over, not copied: the resource gets this frame's, and
    // _occluders last frame's storage, refilled next frame.
    if (auto occluders = sys_con.resource<SceneOccluders>(); occluders.is_valid())
        std::swap(*occluders.operator->().operator->(), _occluders);

    // Only ever raised here, never lowered: a game may have requested a
    // stop itself this frame (a "Quit" menu entry) — overwriting with the
    // window's own state would silently cancel it.
    auto state = sys_con.resource<ecs::EngineState>();
    if (state.is_valid() && _renderer.should_close())
        state->should_stop = true;
}

}

#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "components/components2d.hpp"
#include "components/GlobalTransform.hpp"
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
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

// An entity's placement in render space: the gameplay-to-render mapping
// (see the 3D camera below) applied to its whole GlobalTransform —
// position with z (altitude) becoming render y, rotation re-expressed in
// render axes, scale with y/z swapped.
inline glm::mat4 entity_render_matrix(ecs::GlobalTransform const& global)
{
    Vec3 const scale = global.get_scale();
    Vec3 const safe_scale = glm::max(scale, Vec3{1e-6f});
    glm::mat3 const rotation(
        glm::vec3(global.matrix[0]) / safe_scale.x,
        glm::vec3(global.matrix[1]) / safe_scale.y,
        glm::vec3(global.matrix[2]) / safe_scale.z);

    // Swaps y and z: gameplay (x, y, z = altitude) <-> render (x, y = up,
    // z). Its own inverse, so conjugating by it re-expresses a gameplay
    // rotation in render axes — a yaw around gameplay Z becomes a yaw
    // around render Y (sign flipped, since the swap flips handedness).
    glm::mat3 const swap(1.0f, 0.0f, 0.0f,  0.0f, 0.0f, 1.0f,  0.0f, 1.0f, 0.0f);
    glm::mat3 const render_rotation = swap * rotation * swap;

    Vec3 const pos = global.get_position();
    glm::mat4 entity = glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, pos.z, pos.y));
    entity *= glm::mat4(render_rotation);
    return glm::scale(entity, glm::vec3(scale.x, scale.z, scale.y));
}

// A MeshRenderer: the entity's placement, times the component's own
// model-space import fix-up.
inline Matrix mesh_render_matrix(ecs::GlobalTransform const& global, components3d::MeshRenderer const& mesh)
{
    glm::mat4 fixup = glm::translate(glm::mat4(1.0f), mesh.offset);
    fixup = glm::rotate(fixup, glm::radians(mesh.rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
    fixup = glm::rotate(fixup, glm::radians(mesh.rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
    fixup = glm::rotate(fixup, glm::radians(mesh.rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
    fixup = glm::scale(fixup, glm::vec3(mesh.scale));

    return to_raylib_matrix(entity_render_matrix(global) * fixup);
}

// A Cuboid: the renderer's unit cube (centered on its origin) scaled to
// size, then lifted by half its height so its bottom face sits on the
// entity's own position — all before the entity's placement, so the box
// turns around its base, like a standing object.
inline Matrix cuboid_render_matrix(ecs::GlobalTransform const& global, components3d::Cuboid const& cuboid)
{
    glm::mat4 m = glm::scale(entity_render_matrix(global), cuboid.size);
    m = glm::translate(m, glm::vec3(0.0f, 0.5f, 0.0f));
    return to_raylib_matrix(m);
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

void RaylibRenderSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    _renderer.reload_shaders_if_changed();

    BeginDrawing();

    auto is_visible = [&sys_con](ecs::entity entity) {
        auto &vis = sys_con.get<components2d::Visibility>(entity);
        return !vis || vis->visible;
    };

    // --- Camera ---
    // First active Camera2D wins; its world position comes from the
    // camera entity's own GlobalTransform, like everything else. offset
    // (screen point the target maps to) isn't camera state — it's derived
    // from the window size, defaulting to screen center.
    bool has_active_camera = false;
    ::Camera2D camera{};

    auto window_info = sys_con.resource<WindowInfo>();
    ClearBackground(window_info.is_valid() ? to_raylib_color(window_info->clear_color) : ::BLACK);

    if (window_info.is_valid() && _applied_cursor_mode != window_info->cursor_mode) {
        _renderer.set_cursor_mode(window_info->cursor_mode);
        _applied_cursor_mode = window_info->cursor_mode;
    }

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

    // --- 3D camera ---
    // First active components3d::Camera wins, same "first active one
    // found, fall back if none" convention as Camera2D above. When one is
    // active, the 3D pass below draws the world, and every 2d component
    // (Sprites/Rects/Circles/Text) becomes a screen-space overlay drawn on
    // top of it — HUD, menus — since there's no 2D world camera to place
    // them in anymore.
    bool has_active_camera3d = false;
    ::Camera3D camera3d{};
    Vector3 camera_look_at{ 0.0f, 0.0f, 0.0f };

    float near_plane = 0.5f;
    float far_plane = 1500.0f;
    for (auto [entity, cam] : sys_con.query<components3d::Camera>())
    {
        if (!cam.active) {
            continue;
        }

        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        // Gameplay-to-render mapping for the whole 3D pass: gameplay's
        // (x, y) ground-plane axes become the render world's (x, z) ground
        // plane, and gameplay z (altitude) becomes render Y (up).
        Vec3 pos = global->get_position();
        Vector3 look_at{ pos.x, 0.0f, pos.y };
        camera_look_at = look_at;

        // Third-person: pulled back behind wherever this entity is
        // currently FACING (its own rotation — typically copied from
        // whatever it's chasing, e.g. CameraFollowSystem), not a fixed
        // world direction, so the camera swings around behind the player
        // as they turn.
        //
        // matrix[1] is the entity's local +Y axis after rotation, already
        // scaled (same trick MovementSystem/CollisionSystem use for their
        // own axis extraction) — normalizing removes the scale. Whoever
        // sets this rotation (e.g. bullethell's PlayerControlSystem)
        // builds it as angleAxis(atan2(aim.y, aim.x) + 90°, {0,0,1}),
        // which puts the facing direction at -matrix[1] in gameplay (x, y)
        // space — negated here to turn it back into "forward".
        glm::vec2 gameplay_forward = -glm::normalize(glm::vec2(global->matrix[1]));
        Vector3 forward{ gameplay_forward.x, 0.0f, gameplay_forward.y };

        // Orbit: `distance` away, raised `pitch` above the horizon.
        float const pitch = glm::radians(std::clamp(cam.pitch, -89.0f, 89.0f));
        float const back = std::cos(pitch) * cam.distance;
        camera3d.position = {
            look_at.x - forward.x * back,
            look_at.y + std::sin(pitch) * cam.distance,
            look_at.z - forward.z * back
        };
        camera3d.target = look_at;
        camera3d.up = { 0.0f, 1.0f, 0.0f };
        camera3d.fovy = cam.fov;
        camera3d.projection = CAMERA_PERSPECTIVE;
        near_plane = cam.near_plane;
        far_plane = cam.far_plane;
        has_active_camera3d = true;
        break;
    }

    if (has_active_camera3d) {
        auto environment_resource = sys_con.resource<Environment>();
        // A copy, taken under the resource's lock (held for the whole
        // expression by the LockedAccess temporary).
        Environment const environment = environment_resource.is_valid()
            ? *environment_resource.operator->().operator->()
            : Environment{};

        // --- Lights --- (render space; see components3d::Light)
        SceneUniforms scene;
        scene.ambient = { 0.0f, 0.0f, 0.0f };
        int shadow_light = -1; // the first directional light casts shadows
        bool any_light = false;
        for (auto [entity, light] : sys_con.query<components3d::Light>())
        {
            any_light = true;
            Vector3 const color{
                light.color.r() * light.intensity,
                light.color.g() * light.intensity,
                light.color.b() * light.intensity };

            if (light.type == components3d::Light::Type::Ambient) {
                scene.ambient = Vector3Add(scene.ambient, color);
                continue;
            }
            if (scene.lights.size() >= static_cast<std::size_t>(SceneUniforms::kMaxLights))
                continue;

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
            if (global) {
                Vec3 const pos = global->get_position();
                out.position = { pos.x, pos.z, pos.y };
            }

            switch (light.type) {
                case components3d::Light::Type::Directional:
                    out.type = SceneUniforms::LightType::Directional;
                    if (shadow_light < 0)
                        shadow_light = static_cast<int>(scene.lights.size());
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
            scene.lights.push_back(out);
        }
        // No lights at all: fully lit, i.e. exactly what an unlit scene
        // looked like.
        if (!any_light)
            scene.ambient = { 1.0f, 1.0f, 1.0f };

        scene.view_position = camera3d.position;
        scene.time = static_cast<float>(GetTime());
        scene.specular_strength = any_light ? environment.specular_strength : 0.0f;
        scene.shininess = environment.shininess;
        scene.fog = environment.fog;
        scene.fog_color = { environment.fog_color.r(), environment.fog_color.g(), environment.fog_color.b() };
        scene.fog_start = environment.fog_start;
        scene.fog_end = environment.fog_end;

        // --- The world ---
        // Drawn twice when shadows are on: into the shadow map (depth only,
        // nothing outside the shadow area, no floors — they only receive),
        // then for real. Entities with a custom Material are held back in
        // the real pass and drawn last, grouped by shader, so the GPU
        // switches programs once per shader rather than once per entity.
        struct CustomDraw {
            std::size_t shader;
            int kind; // 0 plane, 1 cuboid, 2 sphere, 3 mesh
            ecs::entity entity;
        };
        std::vector<CustomDraw> custom_draws;

        auto material_of = [&sys_con](ecs::entity entity) -> components3d::Material const* {
            auto &material = sys_con.get<components3d::Material>(entity);
            return (material && material->shader.value() != 0) ? &*material : nullptr;
        };

        auto draw_plane = [&](ecs::entity entity, components3d::Plane const& plane, ecs::GlobalTransform const& global,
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
                to_raylib_color(plane.checker_color), plane.tile_size, plane.specular, material);
            (void)entity;
        };
        auto draw_cuboid = [&](components3d::Cuboid const& cuboid, ecs::GlobalTransform const& global,
            components3d::Material const* material) {
            _renderer.draw_cube(cuboid_render_matrix(global, cuboid), to_raylib_color(cuboid.color), cuboid.specular, material);
        };
        auto sphere_radius = [](components3d::Sphere3D const& sphere, ecs::GlobalTransform const& global) {
            Vec3 const scale = global.get_scale();
            return sphere.radius * (scale.x + scale.y + scale.z) / 3.0f;
        };
        auto draw_sphere = [&](components3d::Sphere3D const& sphere, ecs::GlobalTransform const& global,
            components3d::Material const* material) {
            // Resting on the entity's position, lifted along its own up
            // axis — like a Cuboid, it turns around its base, so a rolling
            // ball (whose physics offset turns with it) stays put.
            float const radius = sphere_radius(sphere, global);
            glm::vec3 const up = glm::normalize(glm::vec3(global.matrix[2]));
            Vec3 const pos = global.get_position() + up * radius;
            _renderer.draw_sphere({ pos.x, pos.z, pos.y }, radius, to_raylib_color(sphere.color), sphere.specular, material);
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
            _renderer.draw_model(mesh.model, mesh_render_matrix(global, mesh),
                to_raylib_color(mesh.tint), clip, time, looping, mesh.specular, material);
        };

        auto draw_world = [&](bool shadow_pass) {
            // Shadow pass: skip what's outside the shadow area anyway.
            float const shadow_reach = environment.shadow_area * 0.75f;
            auto outside_shadow_area = [&](Vec3 const& pos) {
                float const dx = pos.x - camera_look_at.x;
                float const dz = pos.y - camera_look_at.z;
                return dx * dx + dz * dz > shadow_reach * shadow_reach;
            };
            auto defer = [&](ecs::entity entity, components3d::Material const* material, int kind) {
                if (shadow_pass || material == nullptr)
                    return false;
                custom_draws.push_back({ material->shader.value(), kind, entity });
                return true;
            };

            if (!shadow_pass) {
                for (auto [entity, plane] : sys_con.query<components3d::Plane>()) {
                    auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                    if (!is_visible(entity) || !global)
                        continue;
                    components3d::Material const* material = material_of(entity);
                    if (!defer(entity, material, 0))
                        draw_plane(entity, plane, *global, material);
                }
            }
            for (auto [entity, cuboid] : sys_con.query<components3d::Cuboid>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || (shadow_pass && outside_shadow_area(global->get_position())))
                    continue;
                components3d::Material const* material = material_of(entity);
                if (!defer(entity, material, 1))
                    draw_cuboid(cuboid, *global, material);
            }
            for (auto [entity, sphere] : sys_con.query<components3d::Sphere3D>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || (shadow_pass && outside_shadow_area(global->get_position())))
                    continue;
                components3d::Material const* material = material_of(entity);
                if (!defer(entity, material, 2))
                    draw_sphere(sphere, *global, material);
            }
            for (auto [entity, mesh] : sys_con.query<components3d::MeshRenderer>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || (shadow_pass && outside_shadow_area(global->get_position())))
                    continue;
                components3d::Material const* material = material_of(entity);
                if (!defer(entity, material, 3))
                    draw_mesh(entity, mesh, *global, material);
            }
        };

        bool real_shadows = false;
        if (environment.shadows && shadow_light >= 0
            && _renderer.begin_shadow_pass(camera_look_at, scene.lights[static_cast<std::size_t>(shadow_light)].direction,
                environment.shadow_area)) {
            draw_world(true);
            _renderer.end_shadow_pass(scene, shadow_light);
            real_shadows = true;
        }
        _renderer.set_scene(scene);

        rlSetClipPlanes(near_plane, far_plane);
        BeginMode3D(camera3d);
        draw_world(false);

        std::stable_sort(custom_draws.begin(), custom_draws.end(),
            [](CustomDraw const& a, CustomDraw const& b) { return a.shader < b.shader; });
        for (CustomDraw const& draw : custom_draws) {
            auto &global = sys_con.get<ecs::GlobalTransform>(draw.entity);
            components3d::Material const* material = material_of(draw.entity);
            if (!global || material == nullptr)
                continue;
            switch (draw.kind) {
                case 0: if (auto &c = sys_con.get<components3d::Plane>(draw.entity)) draw_plane(draw.entity, *c, *global, material); break;
                case 1: if (auto &c = sys_con.get<components3d::Cuboid>(draw.entity)) draw_cuboid(*c, *global, material); break;
                case 2: if (auto &c = sys_con.get<components3d::Sphere3D>(draw.entity)) draw_sphere(*c, *global, material); break;
                case 3: if (auto &c = sys_con.get<components3d::MeshRenderer>(draw.entity)) draw_mesh(draw.entity, *c, *global, material); break;
                default: break;
            }
        }

        // Blob shadows under anything off the ground — only a stand-in for
        // when real shadows aren't being rendered.
        if (!real_shadows) {
            for (auto [entity, cuboid] : sys_con.query<components3d::Cuboid>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || global->get_position().z <= 0.5f)
                    continue;
                Vec3 const scale = global->get_scale();
                draw_ground_shadow(global->get_position(), std::max(cuboid.size.x * scale.x, cuboid.size.z * scale.y) * 0.6f);
            }
            for (auto [entity, sphere] : sys_con.query<components3d::Sphere3D>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || global->get_position().z <= 0.5f)
                    continue;
                draw_ground_shadow(global->get_position(), sphere_radius(sphere, *global));
            }
            for (auto [entity, mesh] : sys_con.query<components3d::MeshRenderer>()) {
                auto &global = sys_con.get<ecs::GlobalTransform>(entity);
                if (!is_visible(entity) || !global || global->get_position().z <= 0.5f)
                    continue;
                Vec3 const scale = global->get_scale();
                draw_ground_shadow(global->get_position(),
                    _renderer.model_radius(mesh.model) * mesh.scale * std::max(scale.x, scale.y));
            }
        }

        EndMode3D();
        rlSetClipPlanes(RL_CULL_DISTANCE_NEAR, RL_CULL_DISTANCE_FAR);
    }

    // A Camera2D only drives a 2D world when no 3D camera took over.
    bool const world_2d = has_active_camera && !has_active_camera3d;
    if (world_2d) {
        BeginMode2D(camera);
    }

    // --- Sprites --- (2D world pass with a Camera2D, screen-space overlay
    // on top of the 3D world with a 3D camera, plain screen space
    // otherwise — world_2d is only true in the first case)
    // Drawn first (before Rects/Circles/Text) so a background sprite —
    // typically a high-z, slow-parallax entity created before anything
    // else — naturally ends up behind gameplay shapes, without needing
    // real depth-sorted rendering. Entities within this same loop still
    // draw in creation order, so later (foreground) sprites layer over
    // earlier ones as usual.
    for (auto [entity, sprite] : sys_con.query<components2d::Sprite>())
    {
        if (!is_visible(entity)) {
            continue;
        }

        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        const Texture2D* tex = _renderer.get_texture(sprite.texture);
        if (!tex) continue;

        Vector2 world_pos = { global->matrix[3][0], global->matrix[3][1] };
        Vector2 pos = apply_parallax(world_pos, global->matrix[3][2], camera.target, world_2d);
        Vector2 scale = to_raylib_scale2d(*global);
        ::Color tint = to_raylib_color(sprite.tint);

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
        Rectangle dest = { pos.x, pos.y, source.width * scale.x, source.height * scale.y };
        Vector2 origin = { sprite.origin.x * scale.x, sprite.origin.y * scale.y };

        DrawTexturePro(*tex, source, dest, origin, to_raylib_rotation_degrees(*global), tint);
    }

    // --- Rects ---
    for (auto [entity, rect] : sys_con.query<components2d::Rect>())
    {
        if (!is_visible(entity)) {
            continue;
        }

        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        Vector2 world_pos = { global->matrix[3][0], global->matrix[3][1] };
        Vector2 pos = apply_parallax(world_pos, global->matrix[3][2], camera.target, world_2d);
        Vector2 scale = to_raylib_scale2d(*global);
        ::Color color = to_raylib_color(rect.color);

        // pos is the rect's center (like Circle, below) so rotation has a
        // sensible pivot — origin is the offset from rec.x/y to that pivot.
        Rectangle rec = { pos.x, pos.y, rect.size.x * scale.x, rect.size.y * scale.y };
        Vector2 origin = { rec.width / 2.0f, rec.height / 2.0f };

        DrawRectanglePro(rec, origin, to_raylib_rotation_degrees(*global), color);
    }

    // --- Circles ---
    for (auto [entity, circle] : sys_con.query<components2d::Circle>())
    {
        if (!is_visible(entity)) {
            continue;
        }

        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        Vector2 world_pos = { global->matrix[3][0], global->matrix[3][1] };
        Vector2 pos = apply_parallax(world_pos, global->matrix[3][2], camera.target, world_2d);
        Vector2 scale = to_raylib_scale2d(*global);
        ::Color color = to_raylib_color(circle.color);

        // A circle stays a circle under non-uniform scale only by
        // averaging the two axes — no rotation either, it'd be invisible
        // on a plain fill.
        DrawCircleV(pos, circle.radius * (scale.x + scale.y) * 0.5f, color);
    }

    // --- Text --- (same placement rules as the Sprites/Rects/Circles
    // above: in the 2D world with a Camera2D, screen-space otherwise)
    for (auto [entity, text] : sys_con.query<components2d::Text>())
    {
        if (!is_visible(entity)) {
            continue;
        }

        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        // A handle struct (texture id + glyph table pointers) — cheap to copy.
        Font const* custom_font = _renderer.get_font(text.font);
        Font const font = custom_font ? *custom_font : GetFontDefault();
        Vector2 world_pos = { global->matrix[3][0], global->matrix[3][1] };
        Vector2 pos = apply_parallax(world_pos, global->matrix[3][2], camera.target, world_2d);
        Vector2 scale = to_raylib_scale2d(*global);
        ::Color c = to_raylib_color(text.color);
        float const font_size = text.size * scale.y;
        constexpr float kSpacing = 1.0f;

        // Alignment as DrawTextPro's origin (the point of the text that
        // lands on pos), so rotation pivots around that same point.
        Vector2 origin{ 0.0f, 0.0f };
        if (text.align != components2d::Text::Align::Left) {
            float const width = MeasureTextEx(font, text.content.c_str(), font_size, kSpacing).x;
            origin.x = text.align == components2d::Text::Align::Center ? width * 0.5f : width;
        }

        // DrawTextPro (unlike DrawTextEx/DrawText) supports rotation.
        DrawTextPro(font, text.content.c_str(), pos, origin,
            to_raylib_rotation_degrees(*global), font_size, kSpacing, c);
    }

    // After Text too: with a Camera2D, text lives in that same 2D world.
    if (world_2d) {
        EndMode2D();
    }

    EndDrawing();

    // Only ever raised here, never lowered: a game may have requested a
    // stop itself this frame (a "Quit" menu entry) — overwriting with the
    // window's own state would silently cancel it.
    auto state = sys_con.resource<ecs::EngineState>();
    if (state.is_valid() && _renderer.should_close())
        state->should_stop = true;
}

}

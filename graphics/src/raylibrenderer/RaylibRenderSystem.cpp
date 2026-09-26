#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "components/components2d.hpp"
#include "components/GlobalTransform.hpp"
#include "raylib.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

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
    BeginDrawing();
    ClearBackground(::BLACK);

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
    // active, the whole 3D pass below runs INSTEAD of the 2D world pass
    // (Sprites/Rects/Circles) — Text (HUD) always renders in plain 2D
    // screen space regardless, further down, unaffected by either camera.
    bool has_active_camera3d = false;
    ::Camera3D camera3d{};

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
        // (x, y) ground-plane axes — the only two anything currently
        // sets, every native 2d/physics system leaves z at 0 — become the
        // render world's (x, z) ground plane; render Y is "height above
        // the ground," a purely visual convention (see Cuboid/Sphere3D
        // below), never read from gameplay data.
        Vec3 pos = global->get_position();
        Vector3 look_at{ pos.x, 0.0f, pos.y };

        // Third-person: pulled back behind wherever this entity is
        // currently FACING (its own rotation — typically copied from
        // whatever it's chasing, e.g. CameraFollowSystem), not a fixed
        // world direction, so the camera swings around behind the player
        // as they turn to aim instead of always looking the same way.
        //
        // matrix[1] is the entity's local +Y axis after rotation, already
        // scaled (same trick MovementSystem/CollisionSystem use for their
        // own axis extraction) — normalizing removes the scale. Whoever
        // sets this rotation (e.g. bullethell's PlayerControlSystem)
        // builds it as angleAxis(atan2(aim.y, aim.x) + 90°, {0,0,1}),
        // which puts the facing/aim direction at -matrix[1] in gameplay
        // (x, y) space — negated here to turn it back into "forward."
        glm::vec2 gameplay_forward = -glm::normalize(glm::vec2(global->matrix[1]));
        Vector3 forward{ gameplay_forward.x, 0.0f, gameplay_forward.y };

        camera3d.position = {
            look_at.x - forward.x * cam.back_distance,
            cam.height,
            look_at.z - forward.z * cam.back_distance
        };
        camera3d.target = look_at;
        camera3d.up = { 0.0f, 1.0f, 0.0f };
        camera3d.fovy = cam.fov;
        camera3d.projection = CAMERA_PERSPECTIVE;
        has_active_camera3d = true;
        break;
    }

    if (has_active_camera3d) {
        BeginMode3D(camera3d);
        DrawGrid(64, 20.0f);

        for (auto [entity, cuboid] : sys_con.query<components3d::Cuboid>())
        {
            if (!is_visible(entity)) {
                continue;
            }
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!global) {
                continue;
            }

            Vec3 pos = global->get_position();
            Vec3 scale = global->get_scale();
            Vector3 size{ cuboid.size.x * scale.x, cuboid.size.y * scale.y, cuboid.size.z * scale.z };
            // Bottom face at the entity's altitude (gameplay z, 0 = on
            // the ground): half the box's own height above that.
            Vector3 draw_pos{ pos.x, size.y * 0.5f + pos.z, pos.y };
            ::Color color = to_raylib_color(cuboid.color);

            // Yaw: the gameplay-plane angle of the entity's local X axis.
            // The (x, y) -> (x, z) mapping flips handedness (gameplay's
            // x-toward-y is render's x-toward-+z, which a positive
            // rotation around +Y turns the other way), hence the negation.
            float const yaw_deg = -glm::degrees(std::atan2(global->matrix[0][1], global->matrix[0][0]));

            if (std::abs(yaw_deg) < 0.01f) {
                DrawCube(draw_pos, size.x, size.y, size.z, color);
            } else {
                rlPushMatrix();
                rlTranslatef(draw_pos.x, draw_pos.y, draw_pos.z);
                rlRotatef(yaw_deg, 0.0f, 1.0f, 0.0f);
                DrawCube({ 0.0f, 0.0f, 0.0f }, size.x, size.y, size.z, color);
                rlPopMatrix();
            }

            if (pos.z > 0.5f)
                draw_ground_shadow(pos, std::max(size.x, size.z) * 0.6f);
        }

        for (auto [entity, sphere] : sys_con.query<components3d::Sphere3D>())
        {
            if (!is_visible(entity)) {
                continue;
            }
            auto &global = sys_con.get<ecs::GlobalTransform>(entity);
            if (!global) {
                continue;
            }

            Vec3 pos = global->get_position();
            Vec3 scale = global->get_scale();
            float radius = sphere.radius * (scale.x + scale.y + scale.z) / 3.0f;
            Vector3 draw_pos{ pos.x, radius + pos.z, pos.y };

            _renderer.draw_sphere(draw_pos, radius, to_raylib_color(sphere.color));

            if (pos.z > 0.5f)
                draw_ground_shadow(pos, radius);
        }

        EndMode3D();
    }

    if (!has_active_camera3d && has_active_camera) {
        BeginMode2D(camera);
    }

    // --- Sprites --- (2D world pass — skipped while a 3D camera is active)
    if (!has_active_camera3d) {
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
        Vector2 pos = apply_parallax(world_pos, global->matrix[3][2], camera.target, has_active_camera);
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
        Vector2 pos = apply_parallax(world_pos, global->matrix[3][2], camera.target, has_active_camera);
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
        Vector2 pos = apply_parallax(world_pos, global->matrix[3][2], camera.target, has_active_camera);
        Vector2 scale = to_raylib_scale2d(*global);
        ::Color color = to_raylib_color(circle.color);

        // A circle stays a circle under non-uniform scale only by
        // averaging the two axes — no rotation either, it'd be invisible
        // on a plain fill.
        DrawCircleV(pos, circle.radius * (scale.x + scale.y) * 0.5f, color);
    }
    } // !has_active_camera3d

    if (!has_active_camera3d && has_active_camera) {
        EndMode2D();
    }

    // --- Text --- (always 2d screen space — a HUD overlay, independent
    // of whichever world camera, if any, is active above)
    for (auto [entity, text] : sys_con.query<components2d::Text>())
    {
        if (!is_visible(entity)) {
            continue;
        }

        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        const Font* font = _renderer.get_font(text.font);
        Vector2 world_pos = { global->matrix[3][0], global->matrix[3][1] };
        Vector2 pos = apply_parallax(world_pos, global->matrix[3][2], camera.target, has_active_camera);
        Vector2 scale = to_raylib_scale2d(*global);
        ::Color c = to_raylib_color(text.color);

        // DrawTextPro (unlike DrawTextEx/DrawText) supports rotation;
        // GetFontDefault() covers the no-custom-font case so both paths
        // go through the same call.
        DrawTextPro(font ? *font : GetFontDefault(), text.content.c_str(), pos,
            { 0.0f, 0.0f }, to_raylib_rotation_degrees(*global), text.size * scale.y, 1.0f, c);
    }

    EndDrawing();

    auto state = sys_con.resource<ecs::EngineState>();
    if (state.is_valid())
        state->should_stop = _renderer.should_close();
}

}

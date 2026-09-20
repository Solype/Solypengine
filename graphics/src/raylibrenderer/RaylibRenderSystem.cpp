#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "graphics/components2d.hpp"
#include "game/GlobalTransform.hpp"
#include "raylib.h"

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

    if (has_active_camera) {
        BeginMode2D(camera);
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

        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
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

        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
        Vector2 scale = to_raylib_scale2d(*global);
        ::Color color = to_raylib_color(circle.color);

        // A circle stays a circle under non-uniform scale only by
        // averaging the two axes — no rotation either, it'd be invisible
        // on a plain fill.
        DrawCircleV(pos, circle.radius * (scale.x + scale.y) * 0.5f, color);
    }

    // --- Sprites ---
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

        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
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

    // --- Text ---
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
        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
        Vector2 scale = to_raylib_scale2d(*global);
        ::Color c = to_raylib_color(text.color);

        // DrawTextPro (unlike DrawTextEx/DrawText) supports rotation;
        // GetFontDefault() covers the no-custom-font case so both paths
        // go through the same call.
        DrawTextPro(font ? *font : GetFontDefault(), text.content.c_str(), pos,
            { 0.0f, 0.0f }, to_raylib_rotation_degrees(*global), text.size * scale.y, 1.0f, c);
    }

    if (has_active_camera) {
        EndMode2D();
    }

    EndDrawing();

    auto state = sys_con.resource<ecs::EngineState>();
    if (state.is_valid())
        state->should_stop = _renderer.should_close();
}

}

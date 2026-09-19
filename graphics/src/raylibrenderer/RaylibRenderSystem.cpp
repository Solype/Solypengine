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
            ? Vector2{ window_info.get()->width / 2.0f, window_info.get()->height / 2.0f }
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

        Vector2 size = { rect.size.x, rect.size.y };
        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
        ::Color color = to_raylib_color(rect.color);

        DrawRectangleV(pos, size, color);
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
        ::Color color = to_raylib_color(circle.color);

        DrawCircleV(pos, circle.radius, color);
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
        Vector2 origin = { sprite.origin.x, sprite.origin.y };
        ::Color tint = to_raylib_color(sprite.tint);

        DrawTextureEx(*tex, pos, 0.0f, 1.0f, tint);
        (void)origin; // à intégrer selon le système de rotation/scale voulu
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
        ::Color c = to_raylib_color(text.color);

        if (font)
            DrawTextEx(*font, text.content.c_str(), pos, text.size, 1.0f, c);
        else
            DrawText(text.content.c_str(), (int)pos.x, (int)pos.y, (int)text.size, c);
    }

    if (has_active_camera) {
        EndMode2D();
    }

    EndDrawing();

    auto state = sys_con.resource<ecs::EngineState>();
    if (state.is_valid())
        state.get()->should_stop = _renderer.should_close();
}

}

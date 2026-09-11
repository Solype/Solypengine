#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "graphics/components2d.hpp"
#include "game/GlobalTransform.hpp"
#include "raylib.h"
#include <cstdio>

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

    // --- Rects ---
    for (auto [entity, rect] : sys_con.query<components2d::Rect>())
    {
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        Vector2 size = { rect.get_size().x, rect.get_size().y };
        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
        ::Color color = to_raylib_color(rect.get_color());

        DrawRectangleV(pos, size, color);
    }

    // --- Circles ---
    printf("---\n");
    for (auto [entity, circle] : sys_con.query<components2d::Circle>())
    {
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            printf("continue\n");
            continue;
        }

        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
        auto c = circle.get_color();
        ::Color color = to_raylib_color(circle.get_color());
        printf("coucou x%f y%f r%f\n", pos.x, pos.y, circle.get_radius());

        DrawCircleV(pos, circle.get_radius(), color);
    }

    // --- Sprites ---
    for (auto [entity, sprite] : sys_con.query<components2d::Sprite>())
    {
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        const Texture2D* tex = _renderer.get_texture(sprite.get_texture());
        if (!tex) continue;

        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
        Vector2 origin = { sprite.get_origin().x, sprite.get_origin().y };
        ::Color tint = to_raylib_color(sprite.get_tint());

        DrawTextureEx(*tex, pos, 0.0f, 1.0f, tint);
        (void)origin; // à intégrer selon le système de rotation/scale voulu
    }

    // --- Text ---
    for (auto [entity, text] : sys_con.query<components2d::Text>())
    {
        auto &global = sys_con.get<ecs::GlobalTransform>(entity);
        if (!global) {
            continue;
        }

        const Font* font = _renderer.get_font(text.get_font());
        Vector2 pos = { global->matrix[3][0], global->matrix[3][1] };
        ::Color c = to_raylib_color(text.get_color());

        if (font)
            DrawTextEx(*font, text.get_content().c_str(), pos, text.get_size(), 1.0f, c);
        else
            DrawText(text.get_content().c_str(), (int)pos.x, (int)pos.y, (int)text.get_size(), c);
    }
    EndDrawing();
}

}

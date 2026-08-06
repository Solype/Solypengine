#include "graphics/raylibrenderer/RaylibRenderer.hpp"
#include "graphics/raylibrenderer/RaylibRenderSystem.hpp"
#include "graphics/components2d.hpp"
#include "game/GlobalTransform.hpp"
#include "ecs/SystemContext.hpp"
#include "raylib.h"

namespace renderer {

RaylibRenderSystem::RaylibRenderSystem(RaylibRenderer const& renderer)
    : _renderer(renderer)
{
}

void RaylibRenderSystem::run(float, ecs::SystemContext& sys_con)
{
    // --- Rects ---
    for (auto [entity, rect] : sys_con.query<components2d::Rect>())
    {
        auto &global = sys_con.force_get<ecs::GlobalTransform>(entity);

        Vector2 size = { rect.get_size().x, rect.get_size().y };
        Vector2 pos = { global.matrix[3][0], global.matrix[3][1] };
        ::Color color = static_cast<::Color>(rect.get_color().to_rgba8());

        DrawRectangleV(pos, size, color);
    }

    // --- Circles ---
    for (auto [entity, circle] : sys_con.query<components2d::Circle>())
    {
        auto &global = sys_con.force_get<ecs::GlobalTransform>(entity);

        Vector2 pos = { global.matrix[3][0], global.matrix[3][1] };
        auto c = circle.get_color();
        ::Color color = static_cast<::Color>(circle.get_color().to_rgba8());

        DrawCircleV(pos, circle.get_radius(), color);
    }

    // --- Sprites ---
    for (auto [entity, sprite] : sys_con.query<components2d::Sprite>())
    {
        auto &global = sys_con.force_get<ecs::GlobalTransform>(entity);

        const Texture2D* tex = _renderer.get_texture(sprite.get_texture());
        if (!tex) continue;

        Vector2 pos = { global.matrix[3][0], global.matrix[3][1] };
        Vector2 origin = { sprite.get_origin().x, sprite.get_origin().y };
        ::Color tint = static_cast<::Color>(sprite.get_tint().to_rgba8());

        DrawTextureEx(*tex, pos, 0.0f, 1.0f, tint);
        (void)origin; // à intégrer selon le système de rotation/scale voulu
    }

    // --- Text ---
    for (auto [entity, text] : sys_con.query<components2d::Text>())
    {
        auto &global = sys_con.force_get<ecs::GlobalTransform>(entity);

        const Font* font = _renderer.get_font(text.get_font());
        Vector2 pos = { global.matrix[3][0], global.matrix[3][1] };
        ::Color c = static_cast<::Color>(text.get_color().to_rgba8());

        if (font)
            DrawTextEx(*font, text.get_content().c_str(), pos, text.get_size(), 1.0f, c);
        else
            DrawText(text.get_content().c_str(), (int)pos.x, (int)pos.y, (int)text.get_size(), c);
    }
}

}

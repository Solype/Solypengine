#include "SpawnOnClickSystem.hpp"
#include "ClickMarker.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "components/components2d.hpp"
#include "components/Collider2D.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <optional>
#include <random>

void SpawnOnClickSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto cursor = sys_con.event<input::CursorMovedEvent>();
    if (cursor.is_valid()) {
        for (auto const& moved : cursor->read()) {
            _cursor_x = moved.x;
            _cursor_y = moved.y;
        }
    }

    auto clicks = sys_con.event<input::MouseButtonEvent>();
    auto window_info = sys_con.resource<renderer::WindowInfo>();
    if (!clicks.is_valid() || !window_info.is_valid())
        return;

    for (auto const& click : clicks->read()) {
        if (click.button != input::MouseButton::Left || !click.pressed)
            continue;

        // GetMousePosition() (behind CursorMovedEvent) is in screen space,
        // top-left origin — go through the same offset RaylibRenderSystem
        // uses for the active camera, so the marker lands under the
        // cursor instead of shifted by half a window size.
        float world_x = _cursor_x - window_info->width / 2.0f;
        float world_y = _cursor_y - window_info->height / 2.0f;

        std::uniform_real_distribution<float> size_dist(10.0f, 45.0f);
        std::uniform_real_distribution<float> angle_dist(0.0f, 360.0f);
        glm::vec2 size{ size_dist(_rng), size_dist(_rng) };
        float angle_deg = angle_dist(_rng);

        Mat4 matrix = glm::translate(Mat4(1.0f), Vec3{world_x, world_y, 0.0f})
            * glm::rotate(Mat4(1.0f), glm::radians(angle_deg), Vec3{0.0f, 0.0f, 1.0f});

        command.create_entity(
            ecs::GlobalTransform{ std::nullopt, matrix },
            components2d::Rect{ size, renderer::Color::from_rgba8(255, 220, 0) },
            physics::Collider2D{ size / 2.0f },
            game::ClickMarker{}
        );
    }
}

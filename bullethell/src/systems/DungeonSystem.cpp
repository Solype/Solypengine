#include "DungeonSystem.hpp"
#include "Collision.hpp"
#include "NetPlayers.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include <utility>

namespace bullethell {

namespace {

// Low enough for the camera to see over it...
constexpr float kWallHeight = 40.0f;
// ...but solid higher than a jump (~75 units).
constexpr float kWallSolidHeight = 160.0f;

}

void DungeonSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto controls = sys.resource<ArenaControls>();
    auto dungeon = sys.resource<Dungeon>();
    if (!controls.is_valid() || !dungeon.is_valid() || controls->dungeon_seed == dungeon->seed)
        return;

    for (auto [entity, piece] : sys.query<DungeonPiece>())
        command.delete_entity(entity);
    dungeon->seed = controls->dungeon_seed;
    dungeon->layout = dungeon->seed == 0 ? DungeonLayout {} : generate_dungeon(dungeon->seed);

    for (DungeonWall const& wall : dungeon->layout.walls) {
        glm::vec2 const from = dungeon_corner(wall.x, wall.y);
        glm::vec2 const to = dungeon_corner(wall.x + wall.width, wall.y + wall.height);
        glm::vec2 const size { to.x - from.x, from.y - to.y };
        ecs::Transform transform;
        transform.set_local_position({ (from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f, 0.0f });
        auto collider = physics::Collider3D::box({ size.x * 0.5f, size.y * 0.5f, kWallSolidHeight * 0.5f });
        collider.offset = { 0.0f, 0.0f, kWallSolidHeight * 0.5f };
        collider.channels = channel::kScenery;
        // Only the collider: the walls are drawn by chunks, below.
        command.create_entity(ecs::GlobalTransform {}, std::move(transform), DungeonPiece {}, std::move(collider));
    }
    for (components3d::CuboidChunk& chunk :
        dungeon_wall_chunks(dungeon->layout, kWallHeight, renderer::Color::from_rgba8(170, 150, 190)))
        command.create_entity(ecs::GlobalTransform {}, ecs::Transform {}, DungeonPiece {}, std::move(chunk));

    auto make_sign = [&command](glm::vec3 position, char const *content, float size) {
        ecs::Transform transform;
        transform.set_local_position(position);
        components3d::Text3D sign;
        sign.content = content;
        sign.size = size;
        sign.facing = components3d::Facing::Upright;
        sign.color = renderer::Color::from_rgba8(255, 170, 90);
        command.create_entity(ecs::GlobalTransform {}, std::move(transform), DungeonPiece {}, std::move(sign));
    };
    if (dungeon->seed != 0) {
        make_sign({ 0.0f, kDungeonTop, kWallHeight + 15.0f }, "DONJON", 24.0f);
        // From the start the pyramid hides the entrance.
        make_sign({ 0.0f, -150.0f, 4.0f }, "DONJON\nderriere la pyramide", 9.0f);
    }

    // Only those simulated here have a body: a client's copies are left to
    // the server.
    for (auto [entity, avatar, transform, body] : sys.query<PlayerAvatar, ecs::Transform, physics::RigidBody3D>()) {
        if (!inside_dungeon(glm::vec2 { transform.get_local_position() }))
            continue;
        auto& owner = sys.get<net::Owner>(entity);
        transform.set_local_position(spawn_point(owner ? owner->client : 0));
        body.linear_velocity = glm::vec3 { 0.0f };
    }
    for (auto [entity, enemy, transform, body] : sys.query<Enemy, ecs::Transform, physics::RigidBody3D>())
        if (inside_dungeon(glm::vec2 { transform.get_local_position() }))
            command.delete_entity(entity);
}

}

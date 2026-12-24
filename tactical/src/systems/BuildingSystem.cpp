#include "BuildingSystem.hpp"
#include "Effects.hpp"
#include "WeaponSystem.hpp"

void BuildingSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<WeaponSystem>();
}

void BuildingSystem::execute(float, Accessor sys, ecs::Command& command)
{
    using namespace tactical;
    auto level = sys.resource<Level>();
    std::vector<int> const changed = level->building.take_changed();
    // The marks on a block go with it.
    if (!changed.empty())
        for (auto [entity, mark] : sys.query<Mark>())
            if (mark.block.z >= 0 && level->building.at(mark.block) == Material::None)
                command.delete_entity(entity);
    if (!changed.empty())
        for (auto [entity, lamp] : sys.query<Lamp>())
            if (level->building.at(lamp.held) == Material::None)
                command.delete_entity(entity);
    for (int const chunk : changed) {
        auto& shown = level->chunks[static_cast<std::size_t>(chunk)];
        for (ecs::entity const& entity : shown)
            command.delete_entity(entity);
        shown.clear();
        components3d::CuboidChunk walls;
        for (Building::Box const& box : level->building.boxes(chunk)) {
            Solid const solid = solid_of(box.low, box.size, box.material, box.finish);
            glm::vec3 const size = solid.high - solid.low;
            ecs::Transform transform = at(solid.low + glm::vec3(size.x, size.y, 0.0f) * 0.5f);
            physics::Collider3D collider = physics::Collider3D::box(size * 0.5f);
            collider.offset = { 0.0f, 0.0f, size.z * 0.5f };
            // Players and robots climb by Building::stairs_under.
            collider.channels = box.material == Material::Stairs ? channel::kDebris : channel::kSolid | channel::kDebris;
            ecs::GlobalTransform global = placed(transform);
            // Furniture is seen by its details, below.
            if (!furniture(box.material))
                walls.add({ transform.get_local_position(), glm::vec3(size.x, size.z, size.y), color_of(box.material, box.finish), 0.25f, surface_of(box.material) });
            shown.push_back(command.create_entity(std::move(global), std::move(transform), std::move(collider), LevelPiece{}));
        }
        if (level->headless)
            continue;
        // Drawn as one: far cheaper than a Cuboid for each.
        if (!walls.boxes().empty())
            shown.push_back(command.create_entity(placed(ecs::Transform{}), ecs::Transform{}, std::move(walls), LevelPiece{}));
        glm::vec3 const corner = block_corner({ 0, 0, 0 });
        components3d::CuboidChunk look;
        for (Detail const& detail : level->building.details(chunk)) {
            glm::vec3 const size = detail.high - detail.low;
            Paint const paint = paint_of(detail.look);
            look.add({ corner + glm::vec3(glm::vec2(detail.low + detail.high) * 0.5f, detail.low.z), glm::vec3(size.x, size.z, size.y),
                paint.color, paint.specular, paint.surface });
        }
        if (!look.boxes().empty())
            shown.push_back(command.create_entity(placed(ecs::Transform{}), ecs::Transform{}, std::move(look), components3d::NotOccluding{}, LevelPiece{}));
    }
}

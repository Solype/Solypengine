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
    for (int const chunk : level->building.take_changed()) {
        auto& shown = level->chunks[static_cast<std::size_t>(chunk)];
        for (ecs::entity const& entity : shown)
            command.delete_entity(entity);
        shown.clear();
        for (Building::Box const& box : level->building.boxes(chunk)) {
            glm::vec3 const size = glm::vec3(box.size) * kBlock;
            ecs::Transform transform = at(block_corner(box.low) + glm::vec3(size.x, size.y, 0.0f) * 0.5f);
            physics::Collider3D collider = physics::Collider3D::box(size * 0.5f);
            collider.offset = { 0.0f, 0.0f, size.z * 0.5f };
            collider.channels = channel::kSolid | channel::kDebris;
            ecs::GlobalTransform global = placed(transform);
            shown.push_back(command.create_entity(std::move(global), std::move(transform),
                components3d::Cuboid{ glm::vec3(size.x, size.z, size.y), color_of(box.material), box.material == Material::Ceramic ? 1.0f : 0.25f, surface_of(box.material) }, std::move(collider),
                LevelPiece{}));
        }
    }
}

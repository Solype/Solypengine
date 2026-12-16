#include "AvatarVisualSystem.hpp"
#include "NetPlayers.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"
#include <utility>

namespace bullethell {

void AvatarVisualSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto& dressed = sys.components<AvatarDressed>();
    auto& cuboids = sys.components<components3d::Cuboid>();
    auto& globals = sys.components<ecs::GlobalTransform>();
    auto& owners = sys.components<net::Owner>();
    auto& replicated = sys.components<net::Replicated>();

    for (auto [entity, avatar, net_id] : sys.query<PlayerAvatar, net::Replicated>()) {
        if (dressed.contains(entity) || net_id.id == 0)
            continue;
        net::ClientId const owner = owners.contains(entity) ? owners[entity]->client : 0;
        if (!cuboids.contains(entity))
            command.add_component(entity, components3d::Cuboid { glm::vec3 { 16.f }, player_color(owner) });
        else
            cuboids[entity]->color = player_color(owner);
        if (!globals.contains(entity))
            command.add_component(entity, ecs::GlobalTransform {});

        // Its barrel, as on the local player: where it points is where it
        // faces.
        ecs::GlobalTransform barrel_global;
        barrel_global._parent = entity;
        ecs::Transform barrel_transform;
        barrel_transform.set_local_position({ 0.f, -12.f, 5.f });
        command.create_entity(
            std::move(barrel_global),
            std::move(barrel_transform),
            components3d::Cuboid { glm::vec3 { 4.f, 4.f, 12.f }, renderer::Color::from_rgba8(230, 230, 230) },
            AvatarPart { .avatar = net_id.id });
        command.add_component(entity, AvatarDressed {});
    }

    // A part whose avatar is gone (or no longer that network id) goes too.
    for (auto [entity, part, global] : sys.query<AvatarPart, ecs::GlobalTransform>()) {
        bool const attached = global._parent && replicated.contains(*global._parent)
            && replicated[*global._parent]->id == part.avatar;
        if (!attached)
            command.delete_entity(entity);
    }
}

}

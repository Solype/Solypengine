#pragma once

#include "Avatar.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "ecs/Declare.hpp"
#include "graphics/components3d.hpp"
#include "net/Replication.hpp"

namespace bullethell {

// Both sides, every frame: gives the other players a body to look at (a
// cube in their client's color, and a barrel), and removes the barrel of
// a player that left.
SYSTEM(AvatarVisualSystem,
    ecs::Components<ecs::RdComp<PlayerAvatar, AvatarDressed, AvatarPart, net::Replicated, net::Owner, ecs::GlobalTransform, ecs::Transform>, ecs::RWComp<components3d::Cuboid>>)
{
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}

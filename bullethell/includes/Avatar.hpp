#pragma once

#include "ecs/Declare.hpp"
#include <cstdint>

namespace bullethell {

// Component, replicated: this entity is a player (local or remote).
COMPONENT(PlayerAvatar) {};

// Component, local: the avatar has its barrel already (AvatarVisualSystem
// leaves it alone). The local player gets it from the start.
COMPONENT(AvatarDressed) {};

// Component, local: a piece AvatarVisualSystem added to the avatar with
// network id `avatar` (parented to it); deleted when that avatar is gone.
COMPONENT(AvatarPart) {
    READ_ONLY_FIELD(std::uint32_t, avatar, 0)
};

// Component, server: time until a client's player may fire again (the
// local player's is PlayerControlSystem's own).
COMPONENT(Gun) {
    FIELD(float, cooldown, 0.0f, step(0.01f))
};

}

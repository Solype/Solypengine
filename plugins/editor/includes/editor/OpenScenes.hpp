#pragma once

#include "scenes/Scenes.hpp"

namespace editor {

// The game's scenes; nullptr without them. Good until the next frame.
inline scenes::Scenes *open_scenes(ecs::registry& reg)
{
    auto resource = reg.resource<scenes::Scenes>();
    return resource.is_valid() ? resource.operator->().operator->() : nullptr;
}

// The one `entity` is part of: where what is done to it must be recorded to
// be saved. nullptr if it's in none.
inline ecs::Scene *scene_of(ecs::registry& reg, ecs::entity const& entity)
{
    scenes::Scenes const *scenes = open_scenes(reg);
    return scenes ? scenes->of(reg, entity) : nullptr;
}

// Where new objects go; nullptr if no scene is open.
inline ecs::Scene *active_scene(ecs::registry& reg)
{
    scenes::Scenes const *scenes = open_scenes(reg);
    return scenes ? scenes->active() : nullptr;
}

}

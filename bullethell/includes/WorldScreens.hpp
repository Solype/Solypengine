#pragma once

#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include "graphics/Color.hpp"
#include "graphics/RenderId.hpp"
#include <glm/glm.hpp>
#include <optional>
#include <string>

// For the screens standing in the world (Diegetic.cpp, Terminal.cpp).
namespace bullethell {

ecs::entity make_entity(ecs::registry& reg, glm::vec3 position, std::optional<ecs::entity> parent = std::nullopt,
    float yaw_degrees = 0.0f);

// 2D text drawn into the render target `screen` (its pixels, origin
// top-left).
ecs::entity make_screen_text(ecs::registry& reg, renderer::AssetId screen, glm::vec2 at, float size,
    renderer::Color color, std::string content);

}

#pragma once

#include "components/components2d.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include "graphics/RenderId.hpp"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// What DiegeticSystem animates, created when a scene that has it opens.
namespace bullethell {

struct DiegeticEntities {
    ecs::entity camera;
    ecs::entity kills;
    ecs::entity rec_dot;
    // The camera's render target: the pyramid's top crate shows it.
    renderer::AssetId feed{ 0 };
};

DiegeticEntities create_diegetic(ecs::registry& reg);

// Turned by `degrees` around gameplay z.
glm::quat yaw(float degrees);
// The yaw (degrees) that turns an entity's forward (-local Y) toward
// gameplay direction `d`.
float yaw_toward(glm::vec2 d);
// The security camera's yaw at the middle of its pan.
float security_camera_yaw();

// The marker EnemySpawnSystem pins over each robot: what to give the
// enemy entity (a Text, with a WorldAnchor placing it on screen).
components2d::Text enemy_marker_text();
components2d::WorldAnchor enemy_marker_anchor();

}

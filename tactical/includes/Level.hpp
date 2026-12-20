#pragma once

#include "Building.hpp"
#include "Components.hpp"
#include "animation/Pose.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "ecs/Registry.hpp"
#include "graphics/RenderId.hpp"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace tactical {

inline constexpr float kEyeHeight = 165.0f;
inline constexpr float kPlayerRadius = 30.0f;
inline constexpr float kPlayerHeight = 180.0f;

// The model: 4.54 units tall, its feet at its origin, facing the other way.
namespace robot {
inline constexpr char const *kModelPath = "./games/Robot.glb";
inline constexpr float kScale = 36.0f;
inline constexpr int kDeath = 1;
inline constexpr int kIdle = 2;
inline constexpr int kSitting = 7;
}

struct Sounds {
    renderer::AssetId shot{0}, impact{0}, hit{0}, breach{0}, reload{0};
};

// Resource: the game under way.
struct Level {
    std::uint32_t seed = 0;
    Building building;
    // What shows each chunk of it.
    std::vector<std::vector<ecs::entity>> chunks;
    ecs::entity player{ 0, 0 };
    ecs::entity view{ 0, 0 }; // at the eyes, with the camera
    renderer::AssetId robot{0};
    Sounds sounds;
    float time = 0.0f;
    int targets = 0;
    int targets_down = 0;
    int shots = 0;
    int shots_hit = 0;
    bool paused = false;
    // Told under the crosshair for a while.
    std::string message;
    float message_left = 0.0f;

    void tell(std::string text) { message = std::move(text); message_left = 1.2f; }
    bool won() const { return targets > 0 && targets_down == targets; }
};

// `--seed=<n>` of the command line, or any. Never 0.
std::uint32_t first_seed(std::vector<std::string> const& arguments);
std::uint32_t random_seed();

// Another building instead of the one there, the player back outside. With no
// system running (EngineState::between_frames).
void build_level(ecs::registry& reg, std::uint32_t seed);

// Already where it is at its first picture: TransformSystem only comes at the
// next tick.
inline ecs::GlobalTransform placed(ecs::Transform const& transform)
{
    ecs::GlobalTransform global;
    global.matrix = transform.get_local_matrix();
    return global;
}
inline ecs::Transform at(glm::vec3 position, glm::quat rotation = { 1.0f, 0.0f, 0.0f, 0.0f })
{
    ecs::Transform transform;
    transform.set_local_position(position);
    transform.set_local_rotation(rotation);
    return transform;
}

}

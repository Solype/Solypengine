#pragma once

#include "Building.hpp"
#include "Components.hpp"
#include "animation/Pose.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Collider3D.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"
#include "ecs/Registry.hpp"
#include "graphics/RenderId.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tactical {

// Standing: see Stance.
inline constexpr float kEyeHeight = 165.0f;
inline constexpr float kPlayerRadius = 30.0f;
inline constexpr float kPlayerHeight = 180.0f;

// The other players, both hands on their gun: models/make_player.py. The clips
// of the upper body (Gun::clip) go over those of the legs, see AppearanceSystem.
namespace player {
inline constexpr char const *kModelPath = "./games/tactical/player.glb";
inline constexpr float kScale = 98.0f;
inline constexpr float kGunScale = 100.0f;
inline constexpr int kDeath = 0;
inline constexpr int kIdle = 1;
// Eight each, a step a second: the way they go, in eighths of a turn to the
// right, 0 ahead (SoldierState::way).
inline constexpr int kWalk = 2;
inline constexpr int kRun = 10;
inline constexpr int kCrouchWalk = 18;
inline constexpr int kCrouch = 26;
inline constexpr int kAir = 27;
// Of the upper body, for each gun, from Gun::clip.
enum Hold { AtHip, AtHipCrouched, Aimed, AimedCrouched, Sprinting, Reloading, kHolds };
}
// Those to bring down: models/, on one skeleton with the same clips, 1.85
// units tall. They need a Pose, see models/CREDITS.md.
namespace enemy {
inline constexpr std::array<char const *, 3> kModelPaths{ "./games/tactical/punk.glb", "./games/tactical/hoodie.glb", "./games/tactical/worker.glb" };
inline constexpr char const *kWeaponPath = "./games/tactical/pistol.glb";
inline constexpr float kScale = 98.0f;
inline constexpr int kDeath = 0;
inline constexpr int kIdle = 4;
inline constexpr int kGuard = 5;
inline constexpr int kPointing = 6;
inline constexpr int kRun = 16;
inline constexpr int kWalk = 22;
// Hit in the legs: held there in kDeath, crouched; it falls from there.
inline constexpr float kCrippledTime = 0.3f;
}

struct Sounds {
    renderer::AssetId shot{0}, impact{0}, hit{0}, breach{0}, reload{0}, hurt{0}, smash{0};
};

// Heard by the robots, up to `reach`.
struct Noise {
    glm::vec3 at;
    float reach;
};

// What everybody sees or hears, sent to the clients. Solo, nobody reads it.
struct Effect {
    // Pellet: another bullet of the same Shot. Pierce: a wall still there,
    // entered at `from`, toward `to`.
    enum class Kind : std::uint8_t { Shot, RobotShot, Hit, Strike, Blast, Pellet, Pierce };
    Kind kind = Kind::Shot;
    net::ClientId by = 0;
    glm::vec3 from{ 0.0f };
    glm::vec3 to{ 0.0f };
    // Of what it stopped on, if it did.
    glm::vec3 normal{ 0.0f };
};
// Blocks taken out of the building, and which way they fly.
struct Broken {
    std::uint32_t round = 0;
    net::ClientId by = 0;
    glm::vec3 direction{ 0.0f };
    float speed = 0.0f;
    std::vector<glm::ivec3> blocks;
};

// What a client did at a tick, to compare with what the server says of it.
struct Predicted {
    std::uint32_t tick = 0;
    glm::vec3 position{ 0.0f };
    int slot = 0;
    int ammo = 0;
    int spare = 0;
    double seen = 0.0; // see Moved
};

// What the HUD shows for a while, in seconds: GameSystem sees it happen.
struct HudState {
    float marker = 0.0f;
    bool brought_down = false;
    float hurt = 0.0f;
    glm::vec3 hurt_from{ 0.0f };
    float health = 100.0f;
    std::uint8_t hits = 0;
    // Robots down so far, and those the player brought down not told yet.
    int targets_down = 0;
    std::vector<std::string> own;
    std::array<std::string, 3> feed;
    std::array<float, 3> feed_left{};
};

// What is over the game, see MenuSystem.
enum class Screen { None, Main, Join, Style, Pause };

// Resource: the game under way.
struct Level {
    net::Mode mode = net::Mode::Offline;
    bool headless = false;
    // A setting of the menus, `--no-enemies` at first; and what the building
    // there was made with.
    bool with_enemies = true;
    bool built_with_enemies = true;
    // F3, or the menus: the hitboxes, as wires.
    bool show_hitboxes = false;
    // Client: see Mission.
    bool other_version = false;
    // Not on a client: it only predicts its own player.
    bool simulates() const { return mode != net::Mode::Client; }
    // Counts the buildings: see Mission. 0: none yet.
    std::uint32_t round = 0;
    std::uint32_t seed = 0;
    Building building;
    // What shows each chunk of it.
    std::vector<std::vector<ecs::entity>> chunks;
    // The one played here. On a dedicated server, nobody: it has no Soldier.
    ecs::entity player{ 0, 0 };
    glm::vec3 ear{ 0.0f }; // where it hears from
    ecs::entity view{ 0, 0 }; // at the eyes, with the camera
    renderer::AssetId soldier{0};
    // In the order of kGuns, and the arms that hold each.
    std::vector<renderer::AssetId> guns = std::vector(kGuns.size(), renderer::AssetId{ 0 }), arms = guns;
    // In the order of kSights, and what is seen through a scope.
    std::vector<renderer::AssetId> sights = std::vector(kSights.size(), renderer::AssetId{ 0 });
    renderer::AssetId scope_view{ 0 };
    std::array<renderer::AssetId, enemy::kModelPaths.size()> enemies{ renderer::AssetId{0}, renderer::AssetId{0}, renderer::AssetId{0} };
    renderer::AssetId enemy_weapon{0};
    Sounds sounds;
    float time = 0.0f;
    int targets = 0;
    int targets_down = 0;
    int shots = 0;
    int shots_hit = 0;
    Screen screen = Screen::None;
    // This player's, from the menu, and the file it is kept in.
    Style style;
    std::string style_file;
    bool paused() const { return screen != Screen::None; }
    // The click that closed a menu is still held: it isn't a shot.
    bool clicking = false;
    bool lost = false;
    // Since the robots last listened.
    std::vector<Noise> noises;
    // The player's last notice, shown for a while.
    std::uint8_t notices = 0;
    float message_left = 0.0f;
    HudState hud;

    // Server: to send. `by`: by whom, while a system deals with it.
    std::vector<Effect> effects;
    std::vector<Broken> broken;
    net::ClientId by = 0;
    // Server: every block taken out so far, for those who join. Client: what
    // came for a building not there yet.
    std::vector<glm::ivec3> gone;
    std::vector<Broken> waiting;
    // Client.
    std::array<Predicted, 256> predicted{};
    std::uint32_t corrected_tick = 0;

    bool won() const { return targets > 0 && targets_down == targets; }
};

// `--seed=<n>` of the command line, or any. Never 0.
std::uint32_t first_seed(std::vector<std::string> const& arguments);
std::uint32_t random_seed();

// Another building instead of the one there, the player back outside. With no
// system running (EngineState::between_frames).
// `round`: the server's, for a client, which gets the robots and crates from
// it; 0: the next one.
void build_level(ecs::registry& reg, std::uint32_t seed, std::uint32_t round = 0);

// What is around the building, the same for all: a lawn, a street, trees,
// cars to hide behind. Once, in on_init (Grounds.cpp).
void add_grounds(ecs::registry& reg);
// The floor and ceiling of each room, its lamps, and what is over them all.
void add_rooms(ecs::registry& reg, Building const& building);

// Where client `client` (0: the one at the server) starts, outside.
glm::vec3 start_of(Building const& building, net::ClientId client);
// What a player is made of, on the side that plays or simulates it.
void add_soldier(ecs::registry& reg, ecs::entity entity);

// A player's weapon, in 3D: 70 long, the middle of its sight at the origin.
// `gun`: of kGuns.
components3d::MeshRenderer gun_mesh(Level const& level, std::size_t gun);
// What shows a player to the others.
components3d::MeshRenderer soldier_mesh(Level const& level);
// What shows and stops an enemy or a crate, for its copy on a client too.
components3d::MeshRenderer enemy_mesh(Level const& level, std::uint8_t look);
physics::Collider3D enemy_collider();
// Its arm pointing, over the rest.
components3d::AnimationLayers enemy_layers();
// Its back, or a player's: see TargetSystem and AppearanceSystem.
components3d::BoneRotations bent_back();
components3d::Cuboid crate_look();
physics::Collider3D crate_collider();
components3d::Cuboid charge_look(glm::vec3 normal);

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

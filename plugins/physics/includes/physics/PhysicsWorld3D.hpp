#pragma once

#include "physics/Mesh3D.hpp"
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace physics {

// One body as the 3D solver sees it. PhysicsSystem3D keeps one per
// Collider3D entity alive from frame to frame (refreshing it from
// Collider3D/RigidBody3D/Transform in place, then copying the result
// back); tests drive it directly (engine/tests/physics3d_tests.cpp).
struct Body3D {
    enum class Shape { Box, Sphere, Plane, Capsule, Mesh };
    enum class Type { Dynamic, Kinematic, Static };

    // Whoever owns it (PhysicsSystem3D: the entity id). Reported back in
    // contacts, landings and queries; also keys the contact cache.
    std::uint64_t id = 0;

    Shape shape = Shape::Box;
    glm::vec3 half_extents{0.5f};
    float radius = 0.5f;
    // Capsule, along its local z: half its height, round ends included.
    float half_height = 1.0f;
    // Mesh: in the box of `half_extents`. For rays only, touches nothing.
    std::shared_ptr<Mesh3D const> mesh;

    Type type = Type::Dynamic;
    float mass = 1.0f;
    bool lock_rotation = false;

    // Center of the shape, world space.
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 linear_velocity{0.0f};
    glm::vec3 angular_velocity{0.0f};

    float friction = 0.5f;
    float restitution = 0.0f;
    float linear_damping = 0.05f;
    float angular_damping = 0.1f;
    float gravity_scale = 1.0f;
    std::uint32_t channels = 0xFFFFFFFFu;
    bool is_trigger = false;

    // The dynamic body this one is fixed to (its id), if any: they don't
    // collide with each other, nor do two bodies fixed to the same one.
    static constexpr std::uint64_t kNobody = ~std::uint64_t{0};
    std::uint64_t fixed_to = kNobody;

    // Static, but moved by the game all the time (a hitbox on a bone): kept
    // out of the resting bodies' grid, which would be rebuilt at every step.
    bool restless = false;

    bool can_sleep = true;
    bool asleep = false;
    float sleep_timer = 0.0f;
    bool grounded = false;

    // Solver scratch, recomputed every step.
    float inverse_mass = 0.0f;
    glm::vec3 inverse_inertia_local{0.0f};
    // `rotation` as a matrix, and the rotation it was computed from:
    // only recomputed when the body has turned since (never, for
    // anything at rest). The zero quaternion matches no rotation, so a
    // new body always gets one.
    glm::mat3 axes{1.0f};
    glm::quat axes_rotation{0.0f, 0.0f, 0.0f, 0.0f};
    // Static, moved more than once lately: as `restless` until it has been
    // still for settings.settle_time.
    bool unsettled = false;
    float settle_timer = 0.0f; // left, 0: hasn't moved lately
    glm::vec3 last_position{0.0f};
    glm::quat last_rotation{0.0f, 0.0f, 0.0f, 0.0f}; // zero: never stepped
    // Moving enough (before this substep's gravity) to wake sleeping
    // bodies it touches.
    bool wakes_others = false;
    // Where it is in the world's snapshot of those that rest, if it is.
    std::uint32_t resting_slot = 0;

    bool is_dynamic() const { return type == Type::Dynamic; }
    // Moves this step: an awake dynamic body, or any kinematic one.
    bool is_moving() const { return (type == Type::Dynamic && !asleep) || type == Type::Kinematic; }
    // Belongs in the grid of those that stay where they are.
    bool is_resting() const { return !is_moving() && !restless && !unsettled; }
};

struct RayHit3D {
    std::uint64_t id = 0;
    float distance = 0.0f;
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f};
};

// A 3D rigid-body world: box / sphere / capsule / plane shapes, gravity, friction,
// restitution, rotation, stacking, sleeping.
//
// Each step() cuts the frame into equal substeps no longer than
// settings.max_substep (small steps are what keep stacks and fast bodies
// stable), and each substep:
//   1. applies gravity and damping to velocities,
//   2. finds touching pairs — sort-and-sweep on x, then exact contacts
//      (Narrowphase3D.hpp) with up to 4 points per pair,
//   3. solves them with sequential impulses: each contact point's normal
//      impulse never pulls, friction is clamped to friction * normal
//      impulse, a small velocity bias pushes overlapping bodies apart, and
//      last substep's impulses are re-applied first ("warm starting",
//      matched by pair and position) so resting stacks settle instead of
//      jittering,
//   4. integrates positions and rotations.
// Bodies that stay still for settings.sleep_time are put to sleep (no
// longer integrated, treated as static) until a moving body touches them
// or their velocity is set from outside.
//
// Units are the game's: the defaults assume gameplay units roughly
// centimeter-sized (gravity 980), same as physics::Airborne.
class PhysicsWorld3D {
public:
    struct Settings {
        glm::vec3 gravity{0.0f, 0.0f, -980.0f};
        float max_substep = 1.0f / 120.0f;
        // A frame longer than max_substep * max_substeps (a hitch) runs in
        // slow motion rather than exploding.
        int max_substeps = 8;
        int solver_iterations = 10;
        // Fraction of the overlap corrected per second * substep rate,
        // beyond `penetration_slop` (allowed overlap, keeps contacts alive
        // and resting bodies still).
        float position_correction = 0.2f;
        float penetration_slop = 0.5f;
        // Cap on that push-apart speed, so bodies spawned deep inside each
        // other separate instead of shooting off.
        float max_correction_speed = 250.0f;
        // Impacts slower than this don't bounce (restitution ignored), so
        // resting bodies don't jitter.
        float restitution_threshold = 60.0f;
        // Two contact points this close (in body A's own space) across
        // substeps are "the same point" for warm starting.
        float contact_match_distance = 2.0f;
        float sleep_linear_speed = 6.0f;
        float sleep_angular_speed = 0.12f;
        float sleep_time = 0.5f;
        // How long a static body the game keeps moving must stay still to be
        // treated as one that doesn't move.
        float settle_time = 5.0f;
        // A contact counts as ground when its normal is at most ~45
        // degrees from straight against gravity.
        float ground_normal_threshold = 0.7f;
    };

    struct Stats {
        std::size_t bodies = 0;
        std::size_t awake = 0;
        std::size_t candidate_pairs = 0;
        std::size_t contact_pairs = 0;
        std::size_t contact_points = 0;
        int substeps = 0;
        // Substeps that had to rebuild the cached grid of resting bodies
        // (see find_contacts): 0 while nothing settles or wakes.
        int resting_rebuilds = 0;
        float step_ms = 0.0f;
    };

    struct ContactReport {
        std::uint64_t id_a = 0;
        std::uint64_t id_b = 0;
        glm::vec3 normal{0.0f, 0.0f, 1.0f};
        glm::vec3 point{0.0f};
        float impulse = 0.0f;
        bool trigger = false;
    };

    Settings settings;
    Stats stats;

    // The bodies stepped, kept from one step to the next. Their ids must
    // be unique; bodies can be added or edited freely between steps
    // (contacts are cached by id), but go through remove_body() to take
    // one out: that's how the world knows something resting on it must
    // wake up.
    std::vector<Body3D> bodies;

    void step(float dt);

    // Removes bodies[index] by moving the last body into its place (order
    // isn't kept, nothing else moves). If it could hold anything up, every
    // sleeping body wakes on the next step — no tracking of who rested on
    // what.
    void remove_body(std::size_t index);

    // Kicks a dynamic body at the start of the next step (and wakes it):
    // an instant change of momentum (mass * velocity). Given a world
    // `point`, off its center, it also sets it spinning — a crate shot
    // near the top tips over. Unknown ids are ignored.
    void apply_impulse(std::uint64_t id, glm::vec3 impulse, std::optional<glm::vec3> point = std::nullopt);

    // What the last step() produced: every touching pair (once each), and
    // the ids of bodies that became grounded.
    std::vector<ContactReport> const& contacts() const { return _reports; }
    std::vector<std::uint64_t> const& landed() const { return _landed; }

    // Queries against the bodies as of the last step. Triggers are
    // skipped by raycast unless asked for.
    std::optional<RayHit3D> raycast(glm::vec3 origin, glm::vec3 direction, float max_distance,
        std::uint32_t channels = 0xFFFFFFFFu, bool include_triggers = false,
        std::optional<std::uint64_t> ignore = std::nullopt) const;
    std::vector<std::uint64_t> overlap_sphere(glm::vec3 center, float radius,
        std::uint32_t channels = 0xFFFFFFFFu) const;

private:
    struct CachedPoint {
        glm::vec3 local_anchor{0.0f};
        float normal_impulse = 0.0f;
        float tangent_impulse[2] = { 0.0f, 0.0f };
    };

    struct CachedManifold {
        CachedPoint points[4];
        int count = 0;
    };

    struct PairKey {
        std::uint64_t a;
        std::uint64_t b;
        bool operator==(PairKey const& other) const = default;
    };

    struct PairKeyHash {
        std::size_t operator()(PairKey const& key) const
        {
            return static_cast<std::size_t>(key.a * 0x9E3779B97F4A7C15ull ^ (key.b + 0x632BE59BD9B4E019ull + (key.a << 6)));
        }
    };

    // What the solver iterates on: just velocities and inverse masses,
    // packed, instead of the whole Body3D.
    struct SolverBody {
        glm::vec3 linear_velocity{0.0f};
        glm::vec3 angular_velocity{0.0f};
        float inverse_mass = 0.0f;
        glm::mat3 inverse_inertia{0.0f};
    };

    struct ContactConstraint {
        // Three rows per point: 0 = along the normal, 1 and 2 = along the
        // two tangents (friction). Per row, the lever arms crossed with
        // its axis and those turned into angular velocity change per unit
        // impulse, precomputed once per substep.
        struct Point {
            glm::vec3 r_a{0.0f};
            glm::vec3 local_anchor{0.0f};
            float depth = 0.0f;
            glm::vec3 arm_a[3];
            glm::vec3 arm_b[3];
            glm::vec3 turn_a[3];
            glm::vec3 turn_b[3];
            float mass[3] = { 0.0f, 0.0f, 0.0f };
            float impulse[3] = { 0.0f, 0.0f, 0.0f };
            float velocity_bias = 0.0f;
        };

        std::size_t a = 0;
        std::size_t b = 0;
        PairKey key{};
        // normal (from a toward b), then the two tangents.
        glm::vec3 axis[3];
        float friction = 0.0f;
        float restitution = 0.0f;
        int count = 0;
        Point points[4];
    };

    struct BoundsEntry {
        glm::vec3 min;
        glm::vec3 max;
        std::size_t index;
        bool oversized;
    };

    struct GridEntry {
        std::uint64_t key;
        std::uint64_t entry;
    };

    struct PendingImpulse {
        std::uint64_t id;
        glm::vec3 impulse;
        std::optional<glm::vec3> point;
    };

    // What a resting body looked like when the cached grid was built: if
    // any of it changed, the grid is stale.
    struct RestingSnapshot {
        std::size_t index;
        Body3D::Shape shape;
        glm::vec3 position;
        glm::quat rotation;
        glm::vec3 half_extents;
        float radius;
        float half_height;

        bool matches(std::size_t i, Body3D const& body) const
        {
            return index == i && shape == body.shape && position == body.position
                && rotation == body.rotation && half_extents == body.half_extents && radius == body.radius
                && half_height == body.half_height;
        }
    };

    // Drops `entries` into a grid of `1 / inverse_cell`-sized cubes,
    // sorted by cell; entries spanning too many cells are flagged
    // oversized and listed in `oversized` instead.
    static void fill_grid(std::vector<BoundsEntry> &entries, float inverse_cell,
        std::vector<GridEntry> &grid, std::vector<std::size_t> &oversized);
    void rebuild_resting_grid();
    // The rotation matrix of a body whose rotation changed.
    static void update_axes(Body3D &body);

    // The only pass over every body of a step: those that rest and haven't
    // changed cost nothing after it.
    void prepare_bodies(float dt);
    void watch_static_body(Body3D &body, float dt);
    // Whether the cached grid has it as it is.
    bool in_snapshot(std::size_t index) const;
    void apply_pending_impulses();
    void substep(float h);
    void find_contacts(std::vector<ContactConstraint> &out);
    void report(Body3D const& a, Body3D const& b, glm::vec3 normal, glm::vec3 point, float impulse, bool trigger);
    void update_sleep(float dt);

    // Reused frame to frame (cleared, never freed) so the solver doesn't
    // allocate in steady state.
    std::unordered_map<PairKey, CachedManifold, PairKeyHash> _cache;
    std::unordered_map<PairKey, CachedManifold, PairKeyHash> _next_cache;
    std::vector<ContactConstraint> _constraints;
    std::vector<SolverBody> _solver_bodies;
    // Broad phase, moving bodies: rebuilt every substep.
    std::vector<BoundsEntry> _bounds;
    std::vector<GridEntry> _grid;
    // Broad phase, resting bodies (static and asleep): kept across
    // substeps and frames, rebuilt only when one of them changes.
    std::vector<BoundsEntry> _resting_bounds;
    std::vector<GridEntry> _resting_grid;
    std::vector<std::size_t> _resting_oversized;
    std::vector<RestingSnapshot> _resting_snapshot;
    // Cell size both grids use, chosen when the resting one was built.
    float _resting_cell = 1.0f;
    // All but the static bodies that rest, by index: what the substeps go through.
    std::vector<std::size_t> _busy;
    // Of those that rest: how many the snapshot has as they are, and whether it lacks one.
    std::size_t _resting_found = 0;
    bool _resting_changed = false;
    // Within one step only find_contacts itself changes the resting set,
    // by waking bodies: the first substep compares every resting body to
    // the snapshot, later ones only check whether anything woke.
    bool _resting_full_check = true;
    bool _woke_in_contacts = false;
    std::unordered_map<PairKey, std::size_t, PairKeyHash> _report_index;
    std::vector<ContactReport> _reports;
    std::vector<std::uint64_t> _landed;
    std::vector<PendingImpulse> _pending_impulses;
    std::vector<char> _grounded_before;
    std::vector<std::size_t> _planes;
    std::vector<std::size_t> _oversized;

    // Set by remove_body() when the body could hold others up, consumed
    // by the next step.
    // Where those removed since the last step were: what slept there wakes.
    std::vector<std::pair<glm::vec3, glm::vec3>> _left;
};

}

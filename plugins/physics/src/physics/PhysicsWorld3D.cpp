#include "physics/PhysicsWorld3D.hpp"
#include "physics/Narrowphase3D.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <utility>

namespace physics {

namespace {

int shape_rank(Body3D const& body)
{
    switch (body.shape) {
        case Body3D::Shape::Sphere: return 0;
        case Body3D::Shape::Capsule: return 1;
        case Body3D::Shape::Box: return 2;
        case Body3D::Shape::Plane: return 3;
        case Body3D::Shape::Mesh: break;
    }
    return 4;
}

narrowphase::Box as_box(Body3D const& body)
{
    return { body.position, body.axes, body.half_extents };
}

narrowphase::Sphere as_sphere(Body3D const& body)
{
    return { body.position, body.radius };
}

// From the middle of a capsule to the center of each of its round ends.
float half_segment(Body3D const& body)
{
    return std::max(body.half_height - body.radius, 0.0f);
}

narrowphase::Capsule as_capsule(Body3D const& body)
{
    return { body.position, body.axes[2], half_segment(body), body.radius };
}

// 1 / the moments of inertia of a full capsule along its own axes.
glm::vec3 capsule_inverse_inertia(Body3D const& body)
{
    float const r2 = body.radius * body.radius;
    float const height = 2.0f * half_segment(body);
    // The mass is spread by volume: pi r^2 h, and 4/3 pi r^3 for both ends.
    float const ends_share = 4.0f * body.radius / (3.0f * height + 4.0f * body.radius);
    float const ends = body.mass * ends_share;
    float const cylinder = body.mass - ends;
    float const around = cylinder * r2 * 0.5f + ends * r2 * 0.4f;
    float const across = cylinder * (height * height / 12.0f + r2 * 0.25f)
        + ends * (r2 * 0.4f + height * height * 0.25f + height * body.radius * 0.375f);
    return 1.0f / glm::vec3{ across, across, around };
}

// How far along the ray (`direction` of length 1) it enters the sphere: 0
// from inside.
std::optional<float> ray_sphere(glm::vec3 const& origin, glm::vec3 const& direction, glm::vec3 const& center, float radius)
{
    glm::vec3 const m = origin - center;
    float const b = glm::dot(m, direction);
    float const c = glm::dot(m, m) - radius * radius;
    if (c > 0.0f && b > 0.0f)
        return std::nullopt;
    float const discriminant = b * b - c;
    if (discriminant < 0.0f)
        return std::nullopt;
    return std::max(-b - std::sqrt(discriminant), 0.0f);
}

std::optional<float> ray_capsule(glm::vec3 const& origin, glm::vec3 const& direction, narrowphase::Capsule const& capsule)
{
    glm::vec3 const m = origin - capsule.center;
    float const m_along = glm::dot(m, capsule.axis);
    glm::vec3 const inside = m - capsule.axis * glm::clamp(m_along, -capsule.half_segment, capsule.half_segment);
    if (glm::dot(inside, inside) <= capsule.radius * capsule.radius)
        return 0.0f;

    // From outside, the first of what it's made of: both ends, the side.
    glm::vec3 const end = capsule.axis * capsule.half_segment;
    std::optional<float> nearest = ray_sphere(origin, direction, capsule.center + end, capsule.radius);
    if (auto const other = ray_sphere(origin, direction, capsule.center - end, capsule.radius);
        other && (!nearest || *other < *nearest))
        nearest = other;

    float const d_along = glm::dot(direction, capsule.axis);
    glm::vec3 const m_flat = m - capsule.axis * m_along;
    glm::vec3 const d_flat = direction - capsule.axis * d_along;
    float const a = glm::dot(d_flat, d_flat);
    float const b = glm::dot(m_flat, d_flat);
    float const c = glm::dot(m_flat, m_flat) - capsule.radius * capsule.radius;
    float const discriminant = b * b - a * c;
    if (a > 1e-10f && discriminant >= 0.0f) {
        float const side = (-b - std::sqrt(discriminant)) / a;
        if (side >= 0.0f && std::abs(m_along + side * d_along) <= capsule.half_segment && (!nearest || side < *nearest))
            nearest = side;
    }
    return nearest;
}

narrowphase::HalfSpace as_half_space(Body3D const& body)
{
    glm::vec3 const normal = body.axes[2];
    return { normal, glm::dot(normal, body.position) };
}

// `a` ranks before `b` (sphere < capsule < box < plane), see shape_rank.
bool collide(Body3D const& a, Body3D const& b, narrowphase::Manifold &out)
{
    using Shape = Body3D::Shape;
    if (a.shape == Shape::Mesh || b.shape == Shape::Mesh)
        return false;
    if (a.shape == Shape::Sphere) {
        if (b.shape == Shape::Sphere)
            return narrowphase::sphere_sphere(as_sphere(a), as_sphere(b), out);
        if (b.shape == Shape::Capsule)
            return narrowphase::sphere_capsule(as_sphere(a), as_capsule(b), out);
        if (b.shape == Shape::Box)
            return narrowphase::sphere_box(as_sphere(a), as_box(b), out);
        return narrowphase::sphere_half_space(as_sphere(a), as_half_space(b), out);
    }
    if (a.shape == Shape::Capsule) {
        if (b.shape == Shape::Capsule)
            return narrowphase::capsule_capsule(as_capsule(a), as_capsule(b), out);
        if (b.shape == Shape::Box)
            return narrowphase::capsule_box(as_capsule(a), as_box(b), out);
        return narrowphase::capsule_half_space(as_capsule(a), as_half_space(b), out);
    }
    if (a.shape == Shape::Box) {
        if (b.shape == Shape::Box)
            return narrowphase::box_box(as_box(a), as_box(b), out);
        return narrowphase::box_half_space(as_box(a), as_half_space(b), out);
    }
    return false;
}

// World-space half size of the body's axis-aligned bounds.
glm::vec3 bounds_extent(Body3D const& body)
{
    if (body.shape == Body3D::Shape::Sphere)
        return glm::vec3{body.radius};
    if (body.shape == Body3D::Shape::Capsule)
        return glm::abs(body.axes[2]) * half_segment(body) + body.radius;
    glm::vec3 extent{0.0f};
    for (int k = 0; k < 3; ++k)
        extent += glm::abs(body.axes[k]) * body.half_extents[k];
    return extent;
}

// Lowest point of the body along `normal`.
float lowest_along(Body3D const& body, glm::vec3 const& normal)
{
    float const center = glm::dot(normal, body.position);
    if (body.shape == Body3D::Shape::Sphere)
        return center - body.radius;
    if (body.shape == Body3D::Shape::Capsule)
        return center - body.radius - half_segment(body) * std::abs(glm::dot(normal, body.axes[2]));
    float reach = 0.0f;
    for (int k = 0; k < 3; ++k)
        reach += body.half_extents[k] * std::abs(glm::dot(normal, body.axes[k]));
    return center - reach;
}

void tangent_basis(glm::vec3 const& normal, glm::vec3 &t1, glm::vec3 &t2)
{
    if (std::abs(normal.x) >= 0.57735f)
        t1 = glm::normalize(glm::vec3{ normal.y, -normal.x, 0.0f });
    else
        t1 = glm::normalize(glm::vec3{ 0.0f, normal.z, -normal.y });
    t2 = glm::cross(normal, t1);
}

bool moving_noticeably(Body3D const& body, PhysicsWorld3D::Settings const& settings)
{
    return body.is_moving()
        && (glm::dot(body.linear_velocity, body.linear_velocity) > settings.sleep_linear_speed * settings.sleep_linear_speed
            || glm::dot(body.angular_velocity, body.angular_velocity) > settings.sleep_angular_speed * settings.sleep_angular_speed);
}

void wake(Body3D &body)
{
    body.asleep = false;
    body.sleep_timer = 0.0f;
}

// A sphere around it, however it is turned, and a little more. Not of a plane.
float around(Body3D const& body)
{
    float const reach = body.shape == Body3D::Shape::Sphere ? body.radius
        : body.shape == Body3D::Shape::Capsule ? std::max(body.half_height, body.radius)
                                               : glm::length(body.half_extents);
    return reach * 1.001f + 0.01f;
}

constexpr int kMaxCellsPerBody = 64;

glm::ivec3 grid_cell(glm::vec3 const& p, float inverse_cell)
{
    return glm::ivec3{ glm::floor(p * inverse_cell) };
}

// 21 bits per axis: two cells only share a key 2 million cells apart.
std::uint64_t grid_key(glm::ivec3 const& c)
{
    return (static_cast<std::uint64_t>(c.x & 0x1FFFFF) << 42)
        | (static_cast<std::uint64_t>(c.y & 0x1FFFFF) << 21)
        | static_cast<std::uint64_t>(c.z & 0x1FFFFF);
}

// Grid cell size from the bodies' average size: about twice the average
// diameter, so most bodies sit in one to eight cells.
float cell_size(float diameter_sum, std::size_t count)
{
    return count == 0 ? 1.0f : std::max(2.0f * diameter_sum / static_cast<float>(count), 1e-3f);
}

float diameter(glm::vec3 const& extent)
{
    return 2.0f * std::max({ extent.x, extent.y, extent.z });
}

}

void PhysicsWorld3D::step(float dt)
{
    auto const start = std::chrono::steady_clock::now();
    _reports.clear();
    _report_index.clear();
    _landed.clear();
    stats = {};
    stats.bodies = bodies.size();

    if (dt <= 0.0f)
        return;

    prepare_bodies(dt);
    apply_pending_impulses();

    std::vector<char> &grounded_before = _grounded_before;
    grounded_before.resize(bodies.size());
    for (std::size_t const i : _busy) {
        grounded_before[i] = bodies[i].grounded;
        if (bodies[i].is_dynamic() && !bodies[i].asleep)
            bodies[i].grounded = false;
    }

    int const count = std::clamp(static_cast<int>(std::ceil(dt / settings.max_substep)), 1, std::max(settings.max_substeps, 1));
    float const h = std::min(dt / static_cast<float>(count), settings.max_substep);
    _resting_full_check = true;
    for (int i = 0; i < count; ++i)
        substep(h);
    update_sleep(h * static_cast<float>(count));

    for (std::size_t const i : _busy) {
        if (bodies[i].grounded && !grounded_before[i])
            _landed.push_back(bodies[i].id);
        if (bodies[i].is_dynamic() && !bodies[i].asleep)
            ++stats.awake;
    }
    stats.substeps = count;
    stats.contact_pairs = _reports.size();
    stats.step_ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void PhysicsWorld3D::apply_impulse(std::uint64_t id, glm::vec3 impulse, std::optional<glm::vec3> point)
{
    _pending_impulses.push_back({ id, impulse, point });
}

void PhysicsWorld3D::apply_pending_impulses()
{
    for (auto const& pending : _pending_impulses) {
        auto const body = std::find_if(bodies.begin(), bodies.end(), [&](Body3D const& b) { return b.id == pending.id; });
        if (body == bodies.end() || !body->is_dynamic())
            continue;
        wake(*body);
        body->linear_velocity += pending.impulse * body->inverse_mass;
        if (!pending.point || body->lock_rotation)
            continue;
        glm::mat3 const axes = glm::mat3_cast(body->rotation);
        glm::vec3 const local = glm::transpose(axes) * glm::cross(*pending.point - body->position, pending.impulse);
        body->angular_velocity += axes * (body->inverse_inertia_local * local);
    }
    _pending_impulses.clear();
}

void PhysicsWorld3D::remove_body(std::size_t index)
{
    if (index >= bodies.size())
        return;
    // A body that disappeared may have been holding others up: those around
    // it wake, and those around them (prepare_bodies). Only bodies something
    // can rest on count, not bullets (kinematic triggers).
    Body3D const& removed = bodies[index];
    if (!removed.is_trigger && removed.type != Body3D::Type::Kinematic)
        _left.emplace_back(removed.position - bounds_extent(removed), removed.position + bounds_extent(removed));
    if (index + 1 != bodies.size())
        bodies[index] = std::move(bodies.back());
    bodies.pop_back();
}

void PhysicsWorld3D::prepare_bodies(float dt)
{
    // From one to the next: all that rests, directly or not, on what left.
    for (std::size_t next = 0; next < _left.size(); ++next) {
        // What rests on something isn't quite against it.
        constexpr float kAround = 2.0f;
        auto const [low, high] = _left[next];
        for (auto &body : bodies) {
            if (!body.is_dynamic() || !body.asleep)
                continue;
            glm::vec3 const extent = bounds_extent(body);
            if (glm::any(glm::greaterThan(body.position - extent, high + kAround))
                || glm::any(glm::lessThan(body.position + extent, low - kAround)))
                continue;
            wake(body);
            _left.emplace_back(body.position - extent, body.position + extent);
        }
    }
    _left.clear();

    _busy.clear();
    _resting_found = 0;
    _resting_changed = false;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        Body3D &body = bodies[i];
        if (body.shape == Body3D::Shape::Plane)
            body.type = Body3D::Type::Static;

        watch_static_body(body, dt);
        update_axes(body);
        if (body.type == Body3D::Type::Static) {
            body.inverse_mass = 0.0f;
            body.inverse_inertia_local = glm::vec3{0.0f};
            body.asleep = false;
            body.wakes_others = false;
            if (body.shape == Body3D::Shape::Plane || !body.is_resting())
                _busy.push_back(i);
            else if (in_snapshot(i))
                ++_resting_found;
            else
                _resting_changed = true;
            continue;
        }
        _busy.push_back(i);

        if (!body.is_dynamic() || body.mass <= 0.0f) {
            body.inverse_mass = 0.0f;
            body.inverse_inertia_local = glm::vec3{0.0f};
            body.asleep = false;
            continue;
        }

        body.inverse_mass = 1.0f / body.mass;
        if (body.lock_rotation) {
            body.inverse_inertia_local = glm::vec3{0.0f};
            body.angular_velocity = glm::vec3{0.0f};
        } else if (body.shape == Body3D::Shape::Sphere) {
            body.inverse_inertia_local = glm::vec3{2.5f / (body.mass * body.radius * body.radius)};
        } else if (body.shape == Body3D::Shape::Capsule) {
            body.inverse_inertia_local = capsule_inverse_inertia(body);
        } else {
            glm::vec3 const e2 = body.half_extents * body.half_extents;
            body.inverse_inertia_local = glm::vec3{
                3.0f / (body.mass * (e2.y + e2.z)),
                3.0f / (body.mass * (e2.x + e2.z)),
                3.0f / (body.mass * (e2.x + e2.y)),
            };
        }

        // Sleeping bodies keep a zero velocity; anything else means the
        // game set one.
        bool const pushed = body.linear_velocity != glm::vec3{0.0f} || body.angular_velocity != glm::vec3{0.0f};
        if (body.asleep && (pushed || !body.can_sleep))
            wake(body);
    }
}

void PhysicsWorld3D::watch_static_body(Body3D &body, float dt)
{
    if (body.type != Body3D::Type::Static) {
        body.unsettled = false;
        body.settle_timer = 0.0f;
    } else if (body.position == body.last_position && body.rotation == body.last_rotation) {
        if (body.settle_timer <= 0.0f)
            return;
        body.settle_timer -= dt;
        body.unsettled = body.unsettled && body.settle_timer > 0.0f;
        return;
    } else if (body.last_rotation != glm::quat{0.0f, 0.0f, 0.0f, 0.0f}) {
        // Moved once, it may well stay there: only the next time.
        body.unsettled = body.settle_timer > 0.0f;
        body.settle_timer = settings.settle_time;
    }
    body.last_position = body.position;
    body.last_rotation = body.rotation;
}

bool PhysicsWorld3D::in_snapshot(std::size_t index) const
{
    Body3D const& body = bodies[index];
    return body.resting_slot < _resting_snapshot.size() && _resting_snapshot[body.resting_slot].matches(index, body);
}

void PhysicsWorld3D::update_axes(Body3D &body)
{
    if (body.rotation == body.axes_rotation)
        return;
    body.axes = glm::mat3_cast(body.rotation);
    body.axes_rotation = body.rotation;
}

void PhysicsWorld3D::substep(float h)
{
    for (std::size_t const i : _busy) {
        Body3D &body = bodies[i];
        update_axes(body);
        // Measured before gravity: every resting body gains a substep's
        // worth of fall speed below, which would otherwise be enough to
        // keep waking whatever sleeps next to it.
        body.wakes_others = moving_noticeably(body, settings);

        if (!body.is_dynamic() || body.asleep)
            continue;
        body.linear_velocity += settings.gravity * (body.gravity_scale * h);
        body.linear_velocity *= 1.0f / (1.0f + h * body.linear_damping);
        body.angular_velocity *= 1.0f / (1.0f + h * body.angular_damping);
    }

    std::vector<ContactConstraint> &constraints = _constraints;
    constraints.clear();
    find_contacts(constraints);

    // After find_contacts, which may have woken some: sleeping bodies take
    // part in contacts as if they were static.
    std::vector<SolverBody> &solver = _solver_bodies;
    // Only bodies the solver reads get an entry: active ones (moved by
    // impulses, their world inertia computed here, after find_contacts
    // may have woken some), and inactive ones touching something (fixed,
    // but a kinematic one's velocity still counts). The rest, a settled
    // scene's bulk, cost nothing.
    solver.resize(bodies.size());
    for (std::size_t const i : _busy) {
        Body3D const& body = bodies[i];
        if (!body.is_dynamic() || body.asleep)
            continue;
        glm::mat3 const local{
            glm::vec3{ body.inverse_inertia_local.x, 0.0f, 0.0f },
            glm::vec3{ 0.0f, body.inverse_inertia_local.y, 0.0f },
            glm::vec3{ 0.0f, 0.0f, body.inverse_inertia_local.z },
        };
        solver[i] = { body.linear_velocity, body.angular_velocity, body.inverse_mass,
            body.axes * local * glm::transpose(body.axes) };
    }
    for (auto const& c : constraints)
        for (std::size_t i : { c.a, c.b }) {
            Body3D const& body = bodies[i];
            if (!body.is_dynamic() || body.asleep)
                solver[i] = { body.linear_velocity, body.angular_velocity, 0.0f, glm::mat3{0.0f} };
        }

    auto apply = [](SolverBody &a, SolverBody &b, ContactConstraint const& c,
                     ContactConstraint::Point const& p, int row, float impulse) {
        a.linear_velocity -= c.axis[row] * (impulse * a.inverse_mass);
        a.angular_velocity -= p.turn_a[row] * impulse;
        b.linear_velocity += c.axis[row] * (impulse * b.inverse_mass);
        b.angular_velocity += p.turn_b[row] * impulse;
    };
    // Relative velocity of b's contact point against a's, along the row.
    auto speed_along = [](SolverBody const& a, SolverBody const& b, ContactConstraint const& c,
                          ContactConstraint::Point const& p, int row) {
        return glm::dot(b.linear_velocity - a.linear_velocity, c.axis[row])
            + glm::dot(b.angular_velocity, p.arm_b[row]) - glm::dot(a.angular_velocity, p.arm_a[row]);
    };

    // Pre-step: masses, bias, and warm start with last substep's impulses.
    for (auto &c : constraints) {
        SolverBody &a = solver[c.a];
        SolverBody &b = solver[c.b];
        glm::vec3 const center_b = bodies[c.b].position - bodies[c.a].position;
        for (int i = 0; i < c.count; ++i) {
            auto &p = c.points[i];
            glm::vec3 const r_b = p.r_a - center_b;
            for (int row = 0; row < 3; ++row) {
                p.arm_a[row] = glm::cross(p.r_a, c.axis[row]);
                p.arm_b[row] = glm::cross(r_b, c.axis[row]);
                p.turn_a[row] = a.inverse_inertia * p.arm_a[row];
                p.turn_b[row] = b.inverse_inertia * p.arm_b[row];
                float const k = a.inverse_mass + b.inverse_mass
                    + glm::dot(p.arm_a[row], p.turn_a[row]) + glm::dot(p.arm_b[row], p.turn_b[row]);
                p.mass[row] = k > 0.0f ? 1.0f / k : 0.0f;
            }

            float const approach = speed_along(a, b, c, p, 0);
            float const correction = std::min(settings.position_correction / h * std::max(p.depth - settings.penetration_slop, 0.0f), settings.max_correction_speed);
            float const bounce = approach < -settings.restitution_threshold ? -c.restitution * approach : 0.0f;
            p.velocity_bias = std::max(correction, bounce);

            // Squeezed between what doesn't give way, nothing satisfies them all: their
            // impulses would grow from one step to the next, and all come out at once
            // when one leaves.
            if (float const most = settings.max_correction_speed * p.mass[0]; p.impulse[0] > most) {
                p.impulse[1] *= most / p.impulse[0];
                p.impulse[2] *= most / p.impulse[0];
                p.impulse[0] = most;
            }
            for (int row = 0; row < 3; ++row)
                apply(a, b, c, p, row, p.impulse[row]);
        }
    }

    for (int iteration = 0; iteration < settings.solver_iterations; ++iteration) {
        for (auto &c : constraints) {
            SolverBody &a = solver[c.a];
            SolverBody &b = solver[c.b];
            for (int i = 0; i < c.count; ++i) {
                auto &p = c.points[i];

                // Friction first, bounded by the current normal impulse.
                float const limit = c.friction * p.impulse[0];
                for (int row = 1; row < 3; ++row) {
                    float const previous = p.impulse[row];
                    p.impulse[row] = std::clamp(previous - speed_along(a, b, c, p, row) * p.mass[row], -limit, limit);
                    apply(a, b, c, p, row, p.impulse[row] - previous);
                }

                // Normal: push apart (never pull) until the approach speed
                // reaches the bias.
                float const previous = p.impulse[0];
                p.impulse[0] = std::max(previous + p.mass[0] * (p.velocity_bias - speed_along(a, b, c, p, 0)), 0.0f);
                apply(a, b, c, p, 0, p.impulse[0] - previous);
            }
        }
    }

    for (std::size_t const i : _busy) {
        if (!bodies[i].is_dynamic() || bodies[i].asleep)
            continue;
        bodies[i].linear_velocity = solver[i].linear_velocity;
        bodies[i].angular_velocity = solver[i].angular_velocity;
    }

    // Keep this substep's impulses for the next one, and report.
    _next_cache.clear();
    for (auto const& c : constraints) {
        auto &cached = _next_cache[c.key];
        cached.count = c.count;
        float impulse = 0.0f;
        for (int i = 0; i < c.count; ++i) {
            auto const& p = c.points[i];
            cached.points[i] = { p.local_anchor, p.impulse[0], { p.impulse[1], p.impulse[2] } };
            impulse += p.impulse[0];
        }
        report(bodies[c.a], bodies[c.b], c.axis[0], c.points[0].r_a + bodies[c.a].position, impulse, false);
        stats.contact_points += static_cast<std::size_t>(c.count);
    }
    std::swap(_cache, _next_cache);

    for (std::size_t const i : _busy) {
        Body3D &body = bodies[i];
        if (!body.is_moving())
            continue;
        body.position += body.linear_velocity * h;
        if (body.lock_rotation)
            continue;
        glm::quat const spin{ 0.0f, body.angular_velocity.x, body.angular_velocity.y, body.angular_velocity.z };
        body.rotation = glm::normalize(body.rotation + spin * body.rotation * (0.5f * h));
    }
}

void PhysicsWorld3D::fill_grid(std::vector<BoundsEntry> &entries, float inverse_cell,
    std::vector<GridEntry> &grid, std::vector<std::size_t> &oversized)
{
    grid.clear();
    oversized.clear();
    for (std::size_t k = 0; k < entries.size(); ++k) {
        glm::ivec3 const low = grid_cell(entries[k].min, inverse_cell);
        glm::ivec3 const high = grid_cell(entries[k].max, inverse_cell);
        glm::ivec3 const span = high - low + 1;
        if (span.x * span.y * span.z > kMaxCellsPerBody) {
            entries[k].oversized = true;
            oversized.push_back(k);
            continue;
        }
        for (int x = low.x; x <= high.x; ++x)
            for (int y = low.y; y <= high.y; ++y)
                for (int z = low.z; z <= high.z; ++z)
                    grid.push_back({ grid_key({ x, y, z }), k });
    }
    std::sort(grid.begin(), grid.end(), [](GridEntry const& l, GridEntry const& r) { return l.key < r.key; });
}

void PhysicsWorld3D::rebuild_resting_grid()
{
    ++stats.resting_rebuilds;
    _resting_snapshot.clear();
    _resting_bounds.clear();
    // The cell size is chosen from every body, moving ones included, as it
    // was when one grid held everyone: the moving grid reuses it until the
    // next rebuild, both must cut space the same way to be crossed.
    float diameter_sum = 0.0f;
    std::size_t count = 0;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        Body3D &body = bodies[i];
        if (body.shape == Body3D::Shape::Plane)
            continue;
        glm::vec3 const extent = bounds_extent(body);
        diameter_sum += diameter(extent);
        ++count;
        if (!body.is_resting())
            continue;
        body.resting_slot = static_cast<std::uint32_t>(_resting_snapshot.size());
        _resting_snapshot.push_back({ i, body.shape, body.position, body.rotation, body.half_extents, body.radius,
            body.half_height });
        _resting_bounds.push_back({ body.position - extent, body.position + extent, i, false });
    }
    _resting_cell = cell_size(diameter_sum, count);
    fill_grid(_resting_bounds, 1.0f / _resting_cell, _resting_grid, _resting_oversized);
}

void PhysicsWorld3D::find_contacts(std::vector<ContactConstraint> &out)
{
    // Broad phase: bodies' world bounds dropped into a uniform grid of
    // cubes about twice the average body's size; only bodies sharing a
    // cube are tested — a pile stays ~linear, where a sort-and-sweep along
    // one axis degrades to testing whole columns. No hash table: (cell,
    // body) entries are sorted so each cell's bodies end up contiguous.
    // Bodies far bigger than a cell (walls, big platforms) skip the grid
    // and are tested against everyone.
    //
    // Two grids, since a pair where neither body moves never needs testing:
    // - resting bodies (static, asleep) go in one built once and kept
    //   while none of them changes — a settled scene costs one compare per
    //   resting body per substep, not a rebuild and a sort;
    // - moving bodies (awake, kinematic) go in a small one rebuilt every
    //   substep, tested against itself, then looked up in the resting one.
    //
    // Between two steps game code may have changed anything, so every resting
    // body is checked against the snapshot: the static ones by
    // prepare_bodies, those asleep in the first substep; within a
    // step, only a wake-up here (last substep) can change the resting set.
    bool const full_check = std::exchange(_resting_full_check, false);
    bool const woke = std::exchange(_woke_in_contacts, false);
    std::vector<BoundsEntry> &moving = _bounds;
    std::vector<std::size_t> &planes = _planes;
    moving.clear();
    planes.clear();
    // Static ones out of the grid only matter to those.
    std::uint32_t moving_channels = 0;
    for (std::size_t const i : _busy)
        if (bodies[i].is_moving())
            moving_channels |= bodies[i].channels;
    float moving_diameter_sum = 0.0f;
    for (std::size_t const i : _busy) {
        Body3D const& body = bodies[i];
        if (body.shape == Body3D::Shape::Plane) {
            planes.push_back(i);
            continue;
        }
        if (!body.is_resting() && !body.is_moving() && (body.channels & moving_channels) == 0)
            continue;
        if (!body.is_resting()) {
            glm::vec3 const extent = bounds_extent(body);
            moving.push_back({ body.position - extent, body.position + extent, i, false });
            moving_diameter_sum += diameter(extent);
            continue;
        }
        // Anything about the resting set that differs from the snapshot —
        // a body fell asleep or woke, came or went, moved while static
        // (game code), changed shape — makes the cached grid stale.
        if (!full_check)
            continue;
        if (in_snapshot(i))
            ++_resting_found;
        else
            _resting_changed = true;
    }
    if (full_check ? _resting_changed || _resting_found != _resting_snapshot.size() : woke)
        rebuild_resting_grid();

    // No resting body to stay consistent with: size cells after the
    // moving bodies themselves, as if there were a single grid.
    float const cell = _resting_snapshot.empty() ? cell_size(moving_diameter_sum, moving.size()) : _resting_cell;
    float const inverse_cell = 1.0f / cell;
    auto key_of_point = [inverse_cell](glm::vec3 const& p) { return grid_key(grid_cell(p, inverse_cell)); };

    std::vector<GridEntry> &grid = _grid;
    std::vector<std::size_t> &oversized = _oversized;
    fill_grid(moving, inverse_cell, grid, oversized);

    auto bounds_overlap = [](BoundsEntry const& l, BoundsEntry const& r) {
        return l.min.x <= r.max.x && r.min.x <= l.max.x
            && l.min.y <= r.max.y && r.min.y <= l.max.y
            && l.min.z <= r.max.z && r.min.z <= l.max.z;
    };

    glm::vec3 const up = glm::dot(settings.gravity, settings.gravity) > 0.0f
        ? -glm::normalize(settings.gravity)
        : glm::vec3{0.0f, 0.0f, 1.0f};

    auto consider = [&](std::size_t i, std::size_t j) {
        if ((bodies[i].channels & bodies[j].channels) == 0)
            return;
        if (!bodies[i].is_moving() && !bodies[j].is_moving())
            return;
        if (bodies[i].fixed_to == bodies[j].id || bodies[j].fixed_to == bodies[i].id
            || (bodies[i].fixed_to != Body3D::kNobody && bodies[i].fixed_to == bodies[j].fixed_to))
            return;
        ++stats.candidate_pairs;

        if (shape_rank(bodies[i]) > shape_rank(bodies[j])
            || (shape_rank(bodies[i]) == shape_rank(bodies[j]) && bodies[i].id > bodies[j].id))
            std::swap(i, j);
        Body3D &a = bodies[i];
        Body3D &b = bodies[j];

        narrowphase::Manifold manifold;
        if (!collide(a, b, manifold))
            return;

        bool const trigger = a.is_trigger || b.is_trigger;
        if (trigger || (!a.is_dynamic() && !b.is_dynamic())) {
            report(a, b, manifold.normal, manifold.points[0].position, 0.0f, trigger);
            return;
        }

        if (a.is_dynamic() && a.asleep && b.wakes_others) {
            wake(a);
            _woke_in_contacts = true;
        }
        if (b.is_dynamic() && b.asleep && a.wakes_others) {
            wake(b);
            _woke_in_contacts = true;
        }

        if (a.is_dynamic() && !a.asleep && glm::dot(-manifold.normal, up) > settings.ground_normal_threshold)
            a.grounded = true;
        if (b.is_dynamic() && !b.asleep && glm::dot(manifold.normal, up) > settings.ground_normal_threshold)
            b.grounded = true;

        ContactConstraint c;
        c.a = i;
        c.b = j;
        c.key = { a.id, b.id };
        c.axis[0] = manifold.normal;
        tangent_basis(c.axis[0], c.axis[1], c.axis[2]);
        c.friction = std::sqrt(std::max(a.friction, 0.0f) * std::max(b.friction, 0.0f));
        c.restitution = std::max(a.restitution, b.restitution);
        c.count = manifold.count;

        auto const cached = _cache.find(c.key);
        glm::mat3 const to_local_a = glm::transpose(a.axes);
        float const match_sq = settings.contact_match_distance * settings.contact_match_distance;
        for (int k = 0; k < manifold.count; ++k) {
            auto &p = c.points[k];
            p.r_a = manifold.points[k].position - a.position;
            p.depth = manifold.points[k].depth;
            p.local_anchor = to_local_a * p.r_a;
            if (cached == _cache.end())
                continue;
            for (int n = 0; n < cached->second.count; ++n) {
                auto const& old = cached->second.points[n];
                glm::vec3 const d = old.local_anchor - p.local_anchor;
                if (glm::dot(d, d) < match_sq) {
                    p.impulse[0] = old.normal_impulse;
                    p.impulse[1] = old.tangent_impulse[0];
                    p.impulse[2] = old.tangent_impulse[1];
                    break;
                }
            }
        }
        out.push_back(c);
    };

    // Moving against moving.
    for (std::size_t begin = 0; begin < grid.size();) {
        std::size_t end = begin + 1;
        while (end < grid.size() && grid[end].key == grid[begin].key)
            ++end;
        for (std::size_t first = begin; first < end; ++first) {
            for (std::size_t second = first + 1; second < end; ++second) {
                BoundsEntry const& l = moving[grid[first].entry];
                BoundsEntry const& r = moving[grid[second].entry];
                if (!bounds_overlap(l, r))
                    continue;
                // Two bodies can share several cells: only the cell holding
                // the low corner of their overlap handles the pair.
                if (key_of_point(glm::max(l.min, r.min)) != grid[first].key)
                    continue;
                consider(l.index, r.index);
            }
        }
        begin = end;
    }
    for (std::size_t o : oversized)
        for (std::size_t k = 0; k < moving.size(); ++k)
            if (k != o && (!moving[k].oversized || k > o) && bounds_overlap(moving[o], moving[k]))
                consider(moving[o].index, moving[k].index);

    // Moving against resting: each moving body looks up the resting
    // bodies of every cell it covers (same low-corner rule against
    // duplicates). An oversized moving body checks every resting one.
    auto by_key = [](GridEntry const& l, GridEntry const& r) { return l.key < r.key; };
    for (std::size_t k = 0; k < moving.size(); ++k) {
        BoundsEntry const& m = moving[k];
        if (!bodies[m.index].is_moving())
            continue;
        if (m.oversized) {
            for (auto const& r : _resting_bounds)
                if (bounds_overlap(m, r))
                    consider(m.index, r.index);
            continue;
        }
        glm::ivec3 const low = grid_cell(m.min, inverse_cell);
        glm::ivec3 const high = grid_cell(m.max, inverse_cell);
        for (int x = low.x; x <= high.x; ++x)
            for (int y = low.y; y <= high.y; ++y)
                for (int z = low.z; z <= high.z; ++z) {
                    std::uint64_t const key = grid_key({ x, y, z });
                    auto const [first, last] = std::equal_range(_resting_grid.begin(), _resting_grid.end(), GridEntry{ key, 0 }, by_key);
                    for (auto it = first; it != last; ++it) {
                        BoundsEntry const& r = _resting_bounds[it->entry];
                        if (bounds_overlap(m, r) && key_of_point(glm::max(m.min, r.min)) == key)
                            consider(m.index, r.index);
                    }
                }
    }
    // Oversized resting bodies (a big static platform) against the moving
    // ones the loop above looked up by cell.
    for (std::size_t o : _resting_oversized)
        for (auto const& m : moving)
            if (!m.oversized && bounds_overlap(_resting_bounds[o], m))
                consider(m.index, _resting_bounds[o].index);

    // Planes only matter to moving bodies: a plane never moves, and a
    // resting body against it is a resting pair.
    for (std::size_t plane : planes) {
        glm::vec3 const normal = bodies[plane].axes[2];
        float const offset = glm::dot(normal, bodies[plane].position);
        for (auto const& entry : moving)
            if (bodies[entry.index].is_moving() && lowest_along(bodies[entry.index], normal) <= offset)
                consider(entry.index, plane);
    }
}

void PhysicsWorld3D::report(Body3D const& a, Body3D const& b, glm::vec3 normal, glm::vec3 point, float impulse, bool trigger)
{
    PairKey const key{ a.id, b.id };
    auto const [it, inserted] = _report_index.try_emplace(key, _reports.size());
    if (inserted) {
        _reports.push_back({ a.id, b.id, normal, point, impulse, trigger });
        return;
    }
    auto &existing = _reports[it->second];
    if (impulse > existing.impulse) {
        existing.impulse = impulse;
        existing.normal = normal;
        existing.point = point;
    }
}

void PhysicsWorld3D::update_sleep(float dt)
{
    for (std::size_t const i : _busy) {
        Body3D &body = bodies[i];
        if (!body.is_dynamic() || body.asleep)
            continue;
        if (!body.can_sleep) {
            body.sleep_timer = 0.0f;
            continue;
        }
        bool const still = glm::dot(body.linear_velocity, body.linear_velocity) < settings.sleep_linear_speed * settings.sleep_linear_speed
            && glm::dot(body.angular_velocity, body.angular_velocity) < settings.sleep_angular_speed * settings.sleep_angular_speed;
        if (!still) {
            body.sleep_timer = 0.0f;
            continue;
        }
        body.sleep_timer += dt;
        if (body.sleep_timer >= settings.sleep_time) {
            body.asleep = true;
            body.linear_velocity = glm::vec3{0.0f};
            body.angular_velocity = glm::vec3{0.0f};
        }
    }
}

std::optional<RayHit3D> PhysicsWorld3D::raycast(glm::vec3 origin, glm::vec3 direction, float max_distance,
    std::uint32_t channels, bool include_triggers, std::optional<std::uint64_t> ignore) const
{
    float const length = glm::length(direction);
    if (length <= 0.0f)
        return std::nullopt;
    direction /= length;

    std::optional<RayHit3D> best;
    float nearest = max_distance;
    for (auto const& body : bodies) {
        if ((body.channels & channels) == 0 || (body.is_trigger && !include_triggers))
            continue;
        if (ignore && body.id == *ignore)
            continue;
        // Most are nowhere near it.
        if (body.shape != Body3D::Shape::Plane) {
            glm::vec3 const to = body.position - origin;
            glm::vec3 const off = to - direction * glm::clamp(glm::dot(to, direction), 0.0f, nearest);
            float const reach = around(body);
            if (glm::dot(off, off) > reach * reach)
                continue;
        }

        glm::mat3 const axes = glm::mat3_cast(body.rotation);
        float distance = std::numeric_limits<float>::max();
        glm::vec3 normal{0.0f};

        if (body.shape == Body3D::Shape::Sphere) {
            auto const hit = ray_sphere(origin, direction, body.position, body.radius);
            if (!hit)
                continue;
            distance = *hit;
            normal = glm::normalize(origin + direction * distance - body.position);
        } else if (body.shape == Body3D::Shape::Capsule) {
            float const segment = half_segment(body);
            auto const hit = ray_capsule(origin, direction, { body.position, axes[2], segment, body.radius });
            if (!hit)
                continue;
            distance = *hit;
            glm::vec3 const from_center = origin + direction * distance - body.position;
            float const along = glm::clamp(glm::dot(from_center, axes[2]), -segment, segment);
            // From inside, like a box: back where it came from.
            normal = distance > 0.0f ? glm::normalize(from_center - axes[2] * along) : -direction;
        } else if (body.shape == Body3D::Shape::Plane) {
            glm::vec3 const up = axes[2];
            float const facing = glm::dot(up, direction);
            if (facing >= 0.0f)
                continue;
            distance = (glm::dot(up, body.position) - glm::dot(up, origin)) / facing;
            if (distance < 0.0f)
                continue;
            normal = up;
        } else {
            // Slab test in the box's own space.
            glm::mat3 const to_local = glm::transpose(axes);
            glm::vec3 const o = to_local * (origin - body.position);
            glm::vec3 const d = to_local * direction;
            float enter = 0.0f;
            float leave = std::numeric_limits<float>::max();
            int enter_axis = -1;
            bool missed = false;
            for (int k = 0; k < 3 && !missed; ++k) {
                if (std::abs(d[k]) < 1e-8f) {
                    missed = std::abs(o[k]) > body.half_extents[k];
                    continue;
                }
                float t1 = (-body.half_extents[k] - o[k]) / d[k];
                float t2 = (body.half_extents[k] - o[k]) / d[k];
                if (t1 > t2)
                    std::swap(t1, t2);
                if (t1 > enter) {
                    enter = t1;
                    enter_axis = k;
                }
                leave = std::min(leave, t2);
                missed = enter > leave;
            }
            if (missed)
                continue;
            distance = enter;
            normal = enter_axis >= 0
                ? axes[enter_axis] * (d[enter_axis] > 0.0f ? -1.0f : 1.0f)
                : -direction;
            if (body.shape == Body3D::Shape::Mesh) {
                auto const hit = body.mesh ? body.mesh->raycast(o, d) : std::nullopt;
                if (!hit)
                    continue;
                distance = hit->distance;
                normal = axes * hit->normal;
            }
        }

        if (distance <= nearest) {
            nearest = distance;
            best = RayHit3D{ body.id, distance, origin + direction * distance, normal };
        }
    }
    return best;
}

std::vector<std::uint64_t> PhysicsWorld3D::overlap_sphere(glm::vec3 center, float radius, std::uint32_t channels) const
{
    std::vector<std::uint64_t> found;
    narrowphase::Sphere const probe{ center, radius };
    narrowphase::Manifold unused;
    for (auto const& body : bodies) {
        if ((body.channels & channels) == 0)
            continue;
        if (glm::vec3 const off = body.position - center; body.shape != Body3D::Shape::Plane) {
            float const reach = around(body) + radius;
            if (glm::dot(off, off) > reach * reach)
                continue;
        }
        Body3D copy = body;
        copy.axes = glm::mat3_cast(body.rotation);
        bool hit = false;
        switch (body.shape) {
            case Body3D::Shape::Sphere: hit = narrowphase::sphere_sphere(probe, as_sphere(copy), unused); break;
            case Body3D::Shape::Capsule: hit = narrowphase::sphere_capsule(probe, as_capsule(copy), unused); break;
            // shortcut: a mesh as the box around it; its triangles if a blast must tell.
            case Body3D::Shape::Mesh:
            case Body3D::Shape::Box: hit = narrowphase::sphere_box(probe, as_box(copy), unused); break;
            case Body3D::Shape::Plane: hit = narrowphase::sphere_half_space(probe, as_half_space(copy), unused); break;
        }
        if (hit)
            found.push_back(body.id);
    }
    return found;
}

}

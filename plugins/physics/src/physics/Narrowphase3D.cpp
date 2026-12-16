#include "physics/Narrowphase3D.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace physics::narrowphase {

namespace {

// A small fixed-capacity polygon: clipping a quad against 4 planes adds at
// most one vertex per plane, so 8 is the most it can ever hold.
struct Polygon {
    std::array<glm::vec3, 8> points;
    int count = 0;
};

// Sutherland-Hodgman: keeps the part of `in` where dot(normal, p) <= offset.
Polygon clip(Polygon const& in, glm::vec3 const& normal, float offset)
{
    Polygon out;
    if (in.count == 0)
        return out;
    glm::vec3 previous = in.points[in.count - 1];
    float previous_distance = glm::dot(normal, previous) - offset;
    for (int i = 0; i < in.count; ++i) {
        glm::vec3 const current = in.points[i];
        float const distance = glm::dot(normal, current) - offset;
        if ((previous_distance <= 0.0f) != (distance <= 0.0f) && out.count < 8) {
            float const t = previous_distance / (previous_distance - distance);
            out.points[out.count++] = previous + (current - previous) * t;
        }
        if (distance <= 0.0f && out.count < 8)
            out.points[out.count++] = current;
        previous = current;
        previous_distance = distance;
    }
    return out;
}

// Keeps the 4 points that best describe a larger contact patch: the
// deepest one, the one farthest from it, then the two on either side of
// that line that span the most area. Stable enough for resting boxes,
// which is what more than 4 points ever come from.
void add_reduced(ContactPoint const* points, int count, glm::vec3 const& normal, Manifold &out)
{
    if (count <= 4) {
        for (int i = 0; i < count; ++i)
            out.points[i] = points[i];
        out.count = count;
        return;
    }

    int first = 0;
    for (int i = 1; i < count; ++i)
        if (points[i].depth > points[first].depth)
            first = i;

    int second = first;
    float farthest = -1.0f;
    for (int i = 0; i < count; ++i) {
        glm::vec3 const d = points[i].position - points[first].position;
        float const distance = glm::dot(d, d);
        if (distance > farthest) {
            farthest = distance;
            second = i;
        }
    }

    glm::vec3 const line = points[second].position - points[first].position;
    int third = first;
    int fourth = first;
    float most = 0.0f;
    float least = 0.0f;
    for (int i = 0; i < count; ++i) {
        float const area = glm::dot(glm::cross(line, points[i].position - points[first].position), normal);
        if (area > most) {
            most = area;
            third = i;
        }
        if (area < least) {
            least = area;
            fourth = i;
        }
    }

    out.count = 0;
    for (int index : { first, second, third, fourth }) {
        bool duplicate = false;
        for (int i = 0; i < out.count; ++i)
            duplicate = duplicate || out.points[i].position == points[index].position;
        if (!duplicate)
            out.points[out.count++] = points[index];
    }
}

// `ref` owns the separating face (its axis `ref_axis`), `normal` points
// from ref toward inc. Clips inc's face that looks back at ref against
// the sides of ref's face; every clipped vertex under that face is a
// contact.
void face_contact(Box const& ref, Box const& inc, int ref_axis, glm::vec3 const& normal, Manifold &out)
{
    int incident_axis = 0;
    float best = -1.0f;
    for (int k = 0; k < 3; ++k) {
        float const along = std::abs(glm::dot(inc.axes[k], normal));
        if (along > best) {
            best = along;
            incident_axis = k;
        }
    }
    float const sign = glm::dot(inc.axes[incident_axis], normal) > 0.0f ? -1.0f : 1.0f;
    glm::vec3 const face_center = inc.center + inc.axes[incident_axis] * (inc.half_extents[incident_axis] * sign);
    int const iu = (incident_axis + 1) % 3;
    int const iv = (incident_axis + 2) % 3;
    glm::vec3 const u = inc.axes[iu] * inc.half_extents[iu];
    glm::vec3 const v = inc.axes[iv] * inc.half_extents[iv];

    Polygon polygon;
    polygon.points[0] = face_center + u + v;
    polygon.points[1] = face_center - u + v;
    polygon.points[2] = face_center - u - v;
    polygon.points[3] = face_center + u - v;
    polygon.count = 4;

    for (int side : { (ref_axis + 1) % 3, (ref_axis + 2) % 3 }) {
        glm::vec3 const axis = ref.axes[side];
        float const center = glm::dot(axis, ref.center);
        polygon = clip(polygon, axis, center + ref.half_extents[side]);
        polygon = clip(polygon, -axis, -center + ref.half_extents[side]);
    }

    glm::vec3 const face_point = ref.center + normal * ref.half_extents[ref_axis];
    std::array<ContactPoint, 8> points;
    int count = 0;
    for (int i = 0; i < polygon.count; ++i) {
        float const depth = glm::dot(normal, face_point - polygon.points[i]);
        if (depth >= 0.0f)
            points[count++] = { polygon.points[i] + normal * (depth * 0.5f), depth };
    }
    add_reduced(points.data(), count, normal, out);
}

// Where along a capsule's segment, in the box's space (`center`, `axis`), it
// comes closest to the box. The squared distance is convex and quadratic
// between the points where the segment crosses a face's plane, so its slope
// only rises, in straight lines: where it crosses 0 is found exactly.
float closest_to_box(glm::vec3 const& center, glm::vec3 const& axis, float half_segment, glm::vec3 const& half_extents)
{
    auto const slope = [&](float s) {
        glm::vec3 const p = center + axis * s;
        return glm::dot(axis, p - glm::clamp(p, -half_extents, half_extents));
    };
    std::array<float, 8> stops{ -half_segment, half_segment };
    std::size_t count = 2;
    for (int k = 0; k < 3; ++k) {
        if (std::abs(axis[k]) < 1e-6f)
            continue;
        for (float const face : { -half_extents[k], half_extents[k] })
            if (float const s = (face - center[k]) / axis[k]; std::abs(s) < half_segment)
                stops[count++] = s;
    }
    std::sort(stops.begin(), stops.begin() + static_cast<std::ptrdiff_t>(count));

    float previous = stops[0];
    float previous_slope = slope(previous);
    if (previous_slope >= 0.0f)
        return previous;
    for (std::size_t i = 1; i < count; ++i) {
        float const current_slope = slope(stops[i]);
        if (current_slope >= 0.0f)
            return previous + (stops[i] - previous) * (previous_slope / (previous_slope - current_slope));
        previous = stops[i];
        previous_slope = current_slope;
    }
    return previous;
}

// The part of the capsule's segment over the box's face `axis` (on its
// `sign` side), both in the box's space: a contact at each end of it that
// touches.
void capsule_on_face(glm::vec3 const& center, glm::vec3 const& direction, Capsule const& a, Box const& b, int axis,
    float sign, Manifold &out)
{
    float from = -a.half_segment;
    float to = a.half_segment;
    for (int side : { (axis + 1) % 3, (axis + 2) % 3 }) {
        if (std::abs(direction[side]) < 1e-6f) {
            if (std::abs(center[side]) > b.half_extents[side])
                return;
            continue;
        }
        float const s1 = (-b.half_extents[side] - center[side]) / direction[side];
        float const s2 = (b.half_extents[side] - center[side]) / direction[side];
        from = std::max(from, std::min(s1, s2));
        to = std::min(to, std::max(s1, s2));
    }
    if (from > to)
        return;

    glm::vec3 const outward = b.axes[axis] * sign;
    int count = 0;
    for (float const s : { from, to }) {
        if (count == 1 && to - from < 1e-3f)
            break;
        float const depth = a.radius + b.half_extents[axis] - (center[axis] + direction[axis] * s) * sign;
        if (depth >= 0.0f)
            out.points[count++] = { a.center + a.axis * s - outward * (a.radius - depth * 0.5f), depth };
    }
    if (count == 0)
        return;
    out.normal = -outward;
    out.count = count;
}

}

bool sphere_sphere(Sphere const& a, Sphere const& b, Manifold &out)
{
    glm::vec3 const d = b.center - a.center;
    float const distance_sq = glm::dot(d, d);
    float const radii = a.radius + b.radius;
    if (distance_sq > radii * radii)
        return false;

    float const distance = std::sqrt(distance_sq);
    // Concentric: any direction separates them, up is as good as any.
    out.normal = distance > 1e-6f ? d / distance : glm::vec3{0.0f, 0.0f, 1.0f};
    float const depth = radii - distance;
    out.points[0] = { a.center + out.normal * (a.radius - depth * 0.5f), depth };
    out.count = 1;
    return true;
}

bool sphere_box(Sphere const& a, Box const& b, Manifold &out)
{
    glm::mat3 const to_local = glm::transpose(b.axes);
    glm::vec3 const local = to_local * (a.center - b.center);
    glm::vec3 const closest = glm::clamp(local, -b.half_extents, b.half_extents);
    glm::vec3 const d = local - closest;
    float const distance_sq = glm::dot(d, d);
    if (distance_sq > a.radius * a.radius)
        return false;

    if (distance_sq > 1e-10f) {
        float const distance = std::sqrt(distance_sq);
        // From the box's surface out to the sphere; flipped: A -> B.
        glm::vec3 const outward = b.axes * (d / distance);
        out.normal = -outward;
        float const depth = a.radius - distance;
        out.points[0] = { b.center + b.axes * closest - outward * (depth * 0.5f), depth };
        out.count = 1;
        return true;
    }

    // The sphere's center is inside the box: push out through the nearest
    // face.
    int axis = 0;
    float least = std::numeric_limits<float>::max();
    for (int k = 0; k < 3; ++k) {
        float const gap = b.half_extents[k] - std::abs(local[k]);
        if (gap < least) {
            least = gap;
            axis = k;
        }
    }
    glm::vec3 const outward = b.axes[axis] * (local[axis] < 0.0f ? -1.0f : 1.0f);
    out.normal = -outward;
    out.points[0] = { a.center, least + a.radius };
    out.count = 1;
    return true;
}

bool box_box(Box const& a, Box const& b, Manifold &out)
{
    constexpr float kEpsilon = 1e-5f;
    glm::vec3 const t = b.center - a.center;

    float abs_c[3][3];
    bool parallel = false;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            abs_c[i][j] = std::abs(glm::dot(a.axes[i], b.axes[j])) + kEpsilon;
            parallel = parallel || abs_c[i][j] > 1.0f - kEpsilon;
        }
    }

    // Separation along each axis (negative = overlap); the least negative
    // one is the minimum translation needed to part them.
    float face_a = -std::numeric_limits<float>::max();
    int face_a_axis = 0;
    glm::vec3 face_a_normal{0.0f};
    for (int i = 0; i < 3; ++i) {
        float const radius_b = b.half_extents.x * abs_c[i][0] + b.half_extents.y * abs_c[i][1] + b.half_extents.z * abs_c[i][2];
        float const distance = glm::dot(t, a.axes[i]);
        float const separation = std::abs(distance) - (a.half_extents[i] + radius_b);
        if (separation > 0.0f)
            return false;
        if (separation > face_a) {
            face_a = separation;
            face_a_axis = i;
            face_a_normal = distance < 0.0f ? -a.axes[i] : a.axes[i];
        }
    }

    float face_b = -std::numeric_limits<float>::max();
    int face_b_axis = 0;
    glm::vec3 face_b_normal{0.0f};
    for (int j = 0; j < 3; ++j) {
        float const radius_a = a.half_extents.x * abs_c[0][j] + a.half_extents.y * abs_c[1][j] + a.half_extents.z * abs_c[2][j];
        float const distance = glm::dot(t, b.axes[j]);
        float const separation = std::abs(distance) - (radius_a + b.half_extents[j]);
        if (separation > 0.0f)
            return false;
        if (separation > face_b) {
            face_b = separation;
            face_b_axis = j;
            face_b_normal = distance < 0.0f ? -b.axes[j] : b.axes[j];
        }
    }

    // Edge axes are degenerate when two edges are parallel — then some face
    // axis already separates or gives the contact.
    float edge = -std::numeric_limits<float>::max();
    int edge_a = 0;
    int edge_b = 0;
    glm::vec3 edge_normal{0.0f};
    if (!parallel) {
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) {
                glm::vec3 axis = glm::cross(a.axes[i], b.axes[j]);
                float const length = glm::length(axis);
                if (length < 1e-4f)
                    continue;
                axis /= length;
                float radius_a = 0.0f;
                float radius_b = 0.0f;
                for (int k = 0; k < 3; ++k) {
                    radius_a += a.half_extents[k] * std::abs(glm::dot(a.axes[k], axis));
                    radius_b += b.half_extents[k] * std::abs(glm::dot(b.axes[k], axis));
                }
                float const distance = glm::dot(t, axis);
                float const separation = std::abs(distance) - (radius_a + radius_b);
                if (separation > 0.0f)
                    return false;
                if (separation > edge) {
                    edge = separation;
                    edge_a = i;
                    edge_b = j;
                    edge_normal = distance < 0.0f ? -axis : axis;
                }
            }
        }
    }

    // Prefer face contacts (and A's face over B's) unless an edge axis is
    // clearly better: close calls flip-flopping between axes frame to
    // frame is what makes resting boxes jitter.
    constexpr float kRelativeTolerance = 0.95f;
    constexpr float kAbsoluteTolerance = 0.01f;
    float const best_face = std::max(face_a, face_b);

    if (kRelativeTolerance * edge > best_face + kAbsoluteTolerance) {
        // Each box's edge along the chosen axis pair that sticks out the
        // most toward the other box, then the closest points between them.
        glm::vec3 point_a = a.center;
        glm::vec3 point_b = b.center;
        for (int k = 0; k < 3; ++k) {
            if (k != edge_a)
                point_a += a.axes[k] * (a.half_extents[k] * (glm::dot(a.axes[k], edge_normal) > 0.0f ? 1.0f : -1.0f));
            if (k != edge_b)
                point_b += b.axes[k] * (b.half_extents[k] * (glm::dot(b.axes[k], edge_normal) > 0.0f ? -1.0f : 1.0f));
        }
        glm::vec3 const dir_a = a.axes[edge_a];
        glm::vec3 const dir_b = b.axes[edge_b];
        glm::vec3 const r = point_a - point_b;
        float const along = glm::dot(dir_a, dir_b);
        float const c = glm::dot(dir_a, r);
        float const f = glm::dot(dir_b, r);
        float const denominator = 1.0f - along * along;
        float s = denominator > 1e-6f ? (along * f - c) / denominator : 0.0f;
        s = glm::clamp(s, -a.half_extents[edge_a], a.half_extents[edge_a]);
        float tt = glm::clamp(f + s * along, -b.half_extents[edge_b], b.half_extents[edge_b]);
        glm::vec3 const closest_a = point_a + dir_a * s;
        glm::vec3 const closest_b = point_b + dir_b * tt;

        out.normal = edge_normal;
        out.points[0] = { (closest_a + closest_b) * 0.5f, -edge };
        out.count = 1;
        return true;
    }

    if (kRelativeTolerance * face_b > face_a + kAbsoluteTolerance) {
        // B's face is the reference: clip from B toward A, report A -> B.
        face_contact(b, a, face_b_axis, -face_b_normal, out);
        out.normal = face_b_normal;
    } else {
        face_contact(a, b, face_a_axis, face_a_normal, out);
        out.normal = face_a_normal;
    }
    return out.count > 0;
}

bool sphere_half_space(Sphere const& a, HalfSpace const& b, Manifold &out)
{
    float const gap = glm::dot(b.normal, a.center) - b.offset - a.radius;
    if (gap >= 0.0f)
        return false;
    out.normal = -b.normal;
    out.points[0] = { a.center - b.normal * (a.radius + gap * 0.5f), -gap };
    out.count = 1;
    return true;
}

bool box_half_space(Box const& a, HalfSpace const& b, Manifold &out)
{
    std::array<ContactPoint, 8> points;
    int count = 0;
    for (int corner = 0; corner < 8; ++corner) {
        glm::vec3 vertex = a.center;
        for (int k = 0; k < 3; ++k)
            vertex += a.axes[k] * (a.half_extents[k] * ((corner >> k) & 1 ? 1.0f : -1.0f));
        float const gap = glm::dot(b.normal, vertex) - b.offset;
        if (gap < 0.0f)
            points[count++] = { vertex - b.normal * (gap * 0.5f), -gap };
    }
    if (count == 0)
        return false;
    out.normal = -b.normal;
    add_reduced(points.data(), count, out.normal, out);
    return true;
}

bool sphere_capsule(Sphere const& a, Capsule const& b, Manifold &out)
{
    float const along = glm::clamp(glm::dot(a.center - b.center, b.axis), -b.half_segment, b.half_segment);
    glm::vec3 const closest = b.center + b.axis * along;
    if (!sphere_sphere(a, { closest, b.radius }, out))
        return false;
    // Centered right on the segment: out sideways, the shortest way.
    if (glm::vec3 const d = closest - a.center; glm::dot(d, d) <= 1e-12f) {
        glm::vec3 const other = std::abs(b.axis.x) < 0.5f ? glm::vec3{1.0f, 0.0f, 0.0f} : glm::vec3{0.0f, 1.0f, 0.0f};
        out.normal = glm::normalize(glm::cross(b.axis, other));
        out.points[0].position = a.center + out.normal * (a.radius - out.points[0].depth * 0.5f);
    }
    return true;
}

bool capsule_capsule(Capsule const& a, Capsule const& b, Manifold &out)
{
    // Closest points of the two segments, at `s` along a's, `t` along b's.
    glm::vec3 const r = a.center - b.center;
    float const along = glm::dot(a.axis, b.axis);
    float const c = glm::dot(a.axis, r);
    float const f = glm::dot(b.axis, r);
    float const denominator = 1.0f - along * along;
    auto const on_a = [&](float t) { return glm::clamp(t * along - c, -a.half_segment, a.half_segment); };
    auto const on_b = [&](float s) { return glm::clamp(s * along + f, -b.half_segment, b.half_segment); };

    // The part of a's segment that b's runs alongside.
    float const reach = b.half_segment * std::abs(along);
    float const from = std::max(-a.half_segment, -c - reach);
    float const to = std::min(a.half_segment, -c + reach);
    bool const alongside = denominator < 1e-3f && to - from > 1e-3f;

    float s = 0.0f;
    if (alongside)
        s = (from + to) * 0.5f;
    else if (denominator > 1e-6f)
        s = glm::clamp((along * f - c) / denominator, -a.half_segment, a.half_segment);
    float const t = on_b(s);
    if (!alongside)
        s = on_a(t);

    glm::vec3 const d = (b.center + b.axis * t) - (a.center + a.axis * s);
    float const distance_sq = glm::dot(d, d);
    float const radii = a.radius + b.radius;
    if (distance_sq > radii * radii)
        return false;

    float const distance = std::sqrt(distance_sq);
    glm::vec3 normal;
    if (distance > 1e-6f) {
        normal = d / distance;
    } else {
        // Crossing each other: out at right angles to both.
        glm::vec3 const other = std::abs(a.axis.x) < 0.5f ? glm::vec3{1.0f, 0.0f, 0.0f} : glm::vec3{0.0f, 1.0f, 0.0f};
        normal = glm::normalize(denominator > 1e-6f ? glm::cross(a.axis, b.axis) : glm::cross(a.axis, other));
        if (glm::dot(normal, r) > 0.0f)
            normal = -normal;
    }

    int count = 0;
    auto const add = [&](float at, float depth) {
        if (depth >= 0.0f)
            out.points[count++] = { a.center + a.axis * at + normal * (a.radius - depth * 0.5f), depth };
    };
    if (alongside) {
        for (float const at : { from, to })
            add(at, radii - glm::dot((b.center + b.axis * on_b(at)) - (a.center + a.axis * at), normal));
    }
    if (count == 0)
        add(s, radii - distance);
    out.normal = normal;
    out.count = count;
    return true;
}

bool capsule_box(Capsule const& a, Box const& b, Manifold &out)
{
    glm::mat3 const to_local = glm::transpose(b.axes);
    glm::vec3 const center = to_local * (a.center - b.center);
    glm::vec3 const direction = to_local * a.axis;

    float const s = closest_to_box(center, direction, a.half_segment, b.half_extents);
    glm::vec3 const p = center + direction * s;
    glm::vec3 const d = p - glm::clamp(p, -b.half_extents, b.half_extents);
    float const distance_sq = glm::dot(d, d);
    if (distance_sq > a.radius * a.radius)
        return false;

    out.count = 0;
    if (distance_sq > 1e-10f) {
        // The segment is outside: like a sphere at its closest point, but
        // facing a face, all that lies along it.
        float const distance = std::sqrt(distance_sq);
        for (int k = 0; k < 3; ++k)
            if (std::abs(d[k]) > 0.999f * distance)
                capsule_on_face(center, direction, a, b, k, d[k] < 0.0f ? -1.0f : 1.0f, out);
        float const depth = a.radius - distance;
        float deepest = 0.0f;
        for (int i = 0; i < out.count; ++i)
            deepest = std::max(deepest, out.points[i].depth);
        // Nothing along the face, or it's deeper just past its edge.
        if (out.count == 0 || deepest < depth - 0.01f) {
            glm::vec3 const outward = b.axes * (d / distance);
            out.normal = -outward;
            out.points[0] = { a.center + a.axis * s - outward * (a.radius - depth * 0.5f), depth };
            out.count = 1;
        }
        return true;
    }

    // The segment goes through the box: the axis that parts them with the
    // least movement, as in box_box. A face, or an edge and the segment.
    float face = -std::numeric_limits<float>::max();
    int face_axis = 0;
    float edge = -std::numeric_limits<float>::max();
    int edge_axis = 0;
    glm::vec3 edge_normal{0.0f};
    for (int k = 0; k < 3; ++k) {
        float const separation = std::abs(center[k]) - b.half_extents[k] - a.half_segment * std::abs(direction[k]);
        if (separation > face) {
            face = separation;
            face_axis = k;
        }
        glm::vec3 unit{0.0f};
        unit[k] = 1.0f;
        glm::vec3 axis = glm::cross(direction, unit);
        float const length = glm::length(axis);
        if (length < 1e-3f || a.half_segment <= 0.0f)
            continue;
        axis *= (glm::dot(axis, center) < 0.0f ? -1.0f : 1.0f) / length;
        float const edge_separation = glm::dot(axis, center) - glm::dot(glm::abs(axis), b.half_extents);
        if (edge_separation > edge) {
            edge = edge_separation;
            edge_axis = k;
            edge_normal = axis;
        }
    }

    constexpr float kRelativeTolerance = 0.95f;
    constexpr float kAbsoluteTolerance = 0.01f;
    if (kRelativeTolerance * edge > face + kAbsoluteTolerance) {
        // The box's edge that sticks out the most that way, and where the
        // segment comes closest to it.
        glm::vec3 corner{0.0f};
        for (int k = 0; k < 3; ++k)
            if (k != edge_axis)
                corner[k] = edge_normal[k] > 0.0f ? b.half_extents[k] : -b.half_extents[k];
        glm::vec3 across = corner - center;
        across[edge_axis] = 0.0f;
        glm::vec3 flat = direction;
        flat[edge_axis] = 0.0f;
        float const at = glm::clamp(glm::dot(across, flat) / glm::dot(flat, flat), -a.half_segment, a.half_segment);
        glm::vec3 const outward = b.axes * edge_normal;
        float const depth = a.radius - edge;
        out.normal = -outward;
        out.points[0] = { a.center + a.axis * at - outward * (a.radius - depth * 0.5f), depth };
        out.count = 1;
        return true;
    }

    float const sign = center[face_axis] < 0.0f ? -1.0f : 1.0f;
    capsule_on_face(center, direction, a, b, face_axis, sign, out);
    return out.count > 0;
}

bool capsule_half_space(Capsule const& a, HalfSpace const& b, Manifold &out)
{
    int count = 0;
    for (float const s : { -a.half_segment, a.half_segment }) {
        // No longer than a sphere: both ends are the same.
        if (count == 1 && a.half_segment < 1e-3f)
            break;
        glm::vec3 const end = a.center + a.axis * s;
        float const gap = glm::dot(b.normal, end) - b.offset - a.radius;
        if (gap < 0.0f)
            out.points[count++] = { end - b.normal * (a.radius + gap * 0.5f), -gap };
    }
    if (count == 0)
        return false;
    out.normal = -b.normal;
    out.count = count;
    return true;
}

}

#include "HitboxSystem.hpp"
#include "SoldierShape.hpp"
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace {

using namespace tactical;

constexpr float kWire = 0.8f;
constexpr int kSides = 8;

// A thin box from one point to the other: a Cuboid stands on its entity's
// position, along its up axis.
void line(ecs::Command& command, glm::vec3 from, glm::vec3 to, renderer::Color color)
{
    glm::vec3 const way = to - from;
    float const length = glm::length(way);
    if (length < 0.01f)
        return;
    glm::vec3 const up(0.0f, 0.0f, 1.0f);
    glm::vec3 const along = way / length;
    glm::vec3 const axis = glm::cross(up, along);
    glm::quat const turn = glm::length(axis) > 1e-4f ? glm::angleAxis(std::acos(std::clamp(glm::dot(up, along), -1.0f, 1.0f)), glm::normalize(axis))
        : along.z > 0.0f ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f) : glm::angleAxis(std::numbers::pi_v<float>, glm::vec3(1.0f, 0.0f, 0.0f));
    ecs::Transform transform;
    transform.set_local_position(from);
    transform.set_local_rotation(turn);
    ecs::GlobalTransform global = placed(transform);
    command.create_entity(std::move(global), std::move(transform), components3d::Cuboid{ { kWire, length, kWire }, color, 0.0f },
        HitboxWire{}, components3d::NotOccluding{});
}

// Two rings, and lines between them.
void cylinder(ecs::Command& command, glm::vec3 base, glm::vec3 axis, float length, float radius, renderer::Color color)
{
    glm::vec3 const side = glm::normalize(std::abs(axis.z) < 0.9f ? glm::cross(axis, glm::vec3(0.0f, 0.0f, 1.0f)) : glm::cross(axis, glm::vec3(1.0f, 0.0f, 0.0f)));
    glm::vec3 const other = glm::cross(axis, side);
    auto const around = [&](int i) {
        float const angle = static_cast<float>(i) * 2.0f * std::numbers::pi_v<float> / kSides;
        return (side * std::cos(angle) + other * std::sin(angle)) * radius;
    };
    glm::vec3 const top = base + axis * length;
    for (int i = 0; i < kSides; ++i) {
        line(command, base + around(i), base + around(i + 1), color);
        line(command, top + around(i), top + around(i + 1), color);
        if (i % 2 == 0)
            line(command, base + around(i), top + around(i), color);
    }
}

// Three rings.
void sphere(ecs::Command& command, glm::vec3 center, float radius, renderer::Color color)
{
    std::array<std::array<glm::vec3, 2>, 3> const planes{ { { glm::vec3(1, 0, 0), glm::vec3(0, 1, 0) },
        { glm::vec3(1, 0, 0), glm::vec3(0, 0, 1) }, { glm::vec3(0, 1, 0), glm::vec3(0, 0, 1) } } };
    for (auto const& [a, b] : planes)
        for (int i = 0; i < kSides; ++i) {
            float const from = static_cast<float>(i) * 2.0f * std::numbers::pi_v<float> / kSides;
            float const to = static_cast<float>(i + 1) * 2.0f * std::numbers::pi_v<float> / kSides;
            line(command, center + (a * std::cos(from) + b * std::sin(from)) * radius, center + (a * std::cos(to) + b * std::sin(to)) * radius, color);
        }
}

}

void HitboxSystem::execute(float, Accessor sys, ecs::Command& command)
{
    for (auto [entity, wire] : sys.query<HitboxWire>())
        command.delete_entity(entity);
    auto level = sys.resource<Level>();
    if (level->headless)
        return;
    if (auto keys = sys.resource<input::ButtonInput<input::KeyCode>>(); keys.is_valid() && keys->just_pressed(input::KeyCode::F3))
        level->show_hitboxes = !level->show_hitboxes;
    if (!level->show_hitboxes)
        return;

    renderer::Color const legs = renderer::Color::from_rgba8(60, 220, 90);
    renderer::Color const back = renderer::Color::from_rgba8(240, 210, 50);
    renderer::Color const head = renderer::Color::from_rgba8(240, 50, 50);
    renderer::Color const arms = renderer::Color::from_rgba8(60, 170, 240);
    // As pass_through: a capsule on each bone, the head a ball too.
    for (auto [entity, soldier, transform] : sys.query<Soldier, ecs::Transform>()) {
        if (entity == level->player || soldier.state.health <= 0.0f || soldier.state.round != level->round)
            continue;
        for (Capsule const& capsule : capsules_of(stance_of(soldier.state), transform.get_local_position())) {
            renderer::Color const color = capsule.part == BodyPart::Head ? head : capsule.part == BodyPart::Leg ? legs
                : capsule.part == BodyPart::Arm ? arms : back;
            float const length = glm::distance(capsule.from, capsule.to);
            glm::vec3 const axis = length > 0.0f ? (capsule.to - capsule.from) / length : glm::vec3(0.0f, 0.0f, 1.0f);
            cylinder(command, capsule.from, axis, length, capsule.radius, color);
            if (capsule.part == BodyPart::Head)
                sphere(command, (capsule.from + capsule.to) * 0.5f, capsule.radius, color);
        }
    }
    // The robots': boxes on their bones, or meshes.
    for (auto [entity, hitbox, collider, global] : sys.query<Hitbox, physics::Collider3D, ecs::GlobalTransform>()) {
        renderer::Color const color = hitbox.part == BodyPart::Head ? head : hitbox.part == BodyPart::Leg ? legs : hitbox.part == BodyPart::Arm ? arms : back;
        if (collider.shape == physics::Collider3D::Shape::Mesh) {
            auto const placed_at = [&](std::uint32_t i) { return glm::vec3(global.matrix * glm::vec4(collider.offset + collider.mesh->points()[i], 1.0f)); };
            if (collider.mesh)
                for (auto const& [a, b, c] : collider.mesh->triangles())
                    // Each edge is of two triangles, one each way.
                    for (auto const& [from, to] : { std::pair{ a, b }, std::pair{ b, c }, std::pair{ c, a } })
                        if (from < to)
                            line(command, placed_at(from), placed_at(to), color);
            continue;
        }
        auto const corner = [&](int i) {
            glm::vec3 const sign(i & 1 ? 1.0f : -1.0f, i & 2 ? 1.0f : -1.0f, i & 4 ? 1.0f : -1.0f);
            return glm::vec3(global.matrix * glm::vec4(collider.offset + collider.half_extents * sign, 1.0f));
        };
        for (int i = 0; i < 8; ++i)
            for (int bit : { 1, 2, 4 })
                if (!(i & bit))
                    line(command, corner(i), corner(i | bit), color);
    }
}

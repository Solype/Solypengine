#include "HudSystem.hpp"
#include "Controls.hpp"
#include <algorithm>
#include <cmath>

using namespace tactical;
using renderer::Color;

namespace {

Color const kTeam = Color::from_rgba8(70, 150, 255);
Color const kEnemy = Color::from_rgba8(235, 70, 58);
Color const kGone(0.3f, 0.32f, 0.36f, 0.55f);
// Around the crosshair, in pixels.
constexpr float kHurtRadius = 110.0f;
constexpr float kHurtSpread = 0.08f; // radians between two dots

}

void HudSystem::execute(float, Accessor sys, ecs::Command&)
{
    auto locked = sys.resource<Level>().operator->();
    Level const& level = *locked.operator->();
    auto values = sys.resource<ui::Values>();
    auto& weapon = sys.get<Weapon>(level.player);
    auto& health = sys.get<Health>(level.player);
    auto& input = sys.get<input::PlayerInput>(level.player);
    if (!weapon || !health || !input)
        return;
    bool const up = health->left > 0.0f && !level.paused();

    for (auto [entity, shown, box] : sys.query<ShownWhen, ui::Box>())
        box.visible = values.is_valid() && !values->text(shown.value).empty();
    for (auto [entity, overlay, rect] : sys.query<HurtOverlay, components2d::Rect>())
        rect.color = Color(0.7f, 0.0f, 0.0f, health->left <= 0.0f ? 0.45f : std::max(health->hurt * 0.35f, health->left < 30.0f ? 0.12f : 0.0f));

    // Wider apart moving, shooting, or from the hip: the bullets spread.
    float speed = 0.0f;
    if (auto& body = sys.get<physics::RigidBody3D>(level.player))
        speed = glm::length(glm::vec2(body->linear_velocity));
    float const gap = 7.0f + 12.0f * std::min(speed / 330.0f, 1.5f) + 6.0f * weapon->kick;
    for (auto [entity, crosshair, box] : sys.query<Crosshair, ui::Box>()) {
        box.visible = weapon->aim < 0.5f && up;
        box.offset = crosshair.side * (gap + 3.0f);
    }
    // Only while the sight is in front of the eye.
    for (auto [entity, reticle, box] : sys.query<Reticle, ui::Box>())
        box.visible = reticle.sight == static_cast<int>(sight_in(weapon->loadout, weapon->slot)) && weapon->aim > 0.95f && weapon->tucked < 0.05f && weapon->swing <= 0.0f && !level.paused();

    HudState const& hud = level.hud;
    for (auto [entity, marker, box, text] : sys.query<HitMarker, ui::Box, components2d::Text>()) {
        box.visible = hud.marker > 0.0f && up;
        text.color = hud.brought_down ? kEnemy : Color::White;
    }
    // Forward is up the screen, its right on the right.
    float side = 0.0f;
    if (auto& transform = sys.get<ecs::Transform>(level.player)) {
        glm::vec2 const way = glm::vec2(hud.hurt_from - transform->get_local_position());
        side = std::atan2(way.y, way.x) - input->axes[controls::kYawAxis];
    }
    for (auto [entity, mark, box, rect] : sys.query<HurtMark, ui::Box, components2d::Rect>()) {
        float const angle = side + static_cast<float>(mark.index - HurtMark::kDots / 2) * kHurtSpread;
        box.visible = hud.hurt > 0.0f && up;
        box.offset = glm::vec2(std::sin(angle), -std::cos(angle)) * kHurtRadius;
        rect.color = Color(0.9f, 0.16f, 0.12f, std::min(hud.hurt, 1.0f) * 0.9f);
    }

    // Who is still up: the player first, then the others.
    std::vector<bool> team;
    if (sys.get<Soldier>(level.player))
        team.push_back(health->left > 0.0f);
    for (auto [entity, soldier] : sys.query<Soldier>())
        if (entity != level.player) {
            auto& own = sys.get<Health>(entity);
            team.push_back((own && level.simulates() ? own->left : soldier.state.health) > 0.0f);
        }
    int const standing = level.targets - level.targets_down;
    for (auto [entity, pip, box, rect] : sys.query<HudPip, ui::Box, components2d::Rect>()) {
        auto const index = static_cast<std::size_t>(pip.index);
        if (pip.team) {
            box.visible = index < team.size();
            rect.color = box.visible && team[index] ? kTeam : kGone;
        } else {
            box.visible = pip.index < level.targets;
            rect.color = pip.index < standing ? kEnemy : kGone;
        }
    }

    if (auto& soldier = sys.get<Soldier>(level.player))
        for (auto [entity, pill, rect] : sys.query<StealthPill, components2d::Rect>()) {
            using enum Soldier::Stealth;
            Color const color = soldier->stealth == Seen ? Color::from_rgba8(205, 45, 38) : soldier->stealth == Searched ? Color::from_rgba8(214, 132, 24)
                                                                                         : Color::from_rgba8(40, 130, 76);
            rect.color = Color(color.r(), color.g(), color.b(), 0.85f);
        }
}

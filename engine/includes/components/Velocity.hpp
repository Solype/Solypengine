#pragma once

#include <glm/glm.hpp>

namespace physics {

// Direction (kept normalized) and a scalar speed, capped at max_speed —
// kept apart instead of one combined vector so "how fast" and "which
// way" can be reasoned about independently, and so nothing can silently
// exceed max_speed by writing an oversized vector directly. Both are set
// together via set(), never individually, so they can't end up
// inconsistent with each other (or with the cap) for a moment.
//
// Units per second, in the same 2D space Transform's local position
// lives in. Set from any system that decides how an entity should move
// (input, AI, "fire and forget" on spawn); MovementSystem is the one
// place that actually integrates vector() into Transform every frame —
// nothing else should call Transform::set_local_position for plain
// translation.
class Velocity {
public:
    explicit Velocity(float max_speed = 1000.0f) : _max_speed(max_speed) {}

    // dir needs not be unit length — it's normalized here. desired_speed
    // is clamped to [0, max_speed].
    void set(glm::vec2 dir, float desired_speed);

    void set_max_speed(float max_speed) { _max_speed = max_speed; }

    glm::vec2 direction() const { return _direction; }
    float speed() const { return _speed; }
    float max_speed() const { return _max_speed; }

    // The actual per-second displacement: direction * speed.
    glm::vec2 vector() const { return _direction * _speed; }

private:
    glm::vec2 _direction{0.0f, 0.0f};
    float _speed{0.0f};
    float _max_speed;
};

}

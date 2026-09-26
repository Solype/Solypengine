#include "systems/SpriteAnimationSystem.hpp"
#include "ecs/Command.hpp"

// Measured (not assumed) before settling on a plain loop here: dispatching
// this per-entity via Command::foreach costs far more in thread-pool
// overhead (lock + queue + condition_variable wake) than the handful of
// arithmetic ops per entity it would be parallelizing — see
// MovementSystem's identical note and Command::foreach's own doc comment.
void SpriteAnimationSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    for (auto [entity, anim, frame] : sys_con.query<components2d::SpriteAnimation, components2d::SpriteFrame>()) {
        if (anim.frame_count <= 0)
            continue;

        anim.timer += dt;
        while (anim.timer >= anim.frame_duration && anim.frame_duration > 0.0f) {
            anim.timer -= anim.frame_duration;

            if (anim.current_frame + 1 < anim.frame_count) {
                ++anim.current_frame;
            } else if (anim.looping) {
                anim.current_frame = 0;
            } else {
                anim.timer = 0.0f;
                break;
            }
        }

        int columns = anim.columns > 0 ? anim.columns : 1;
        int frame_x = anim.current_frame % columns;
        int frame_y = anim.current_frame / columns;

        frame.offset = { frame_x * anim.frame_size.x, frame_y * anim.frame_size.y };
        frame.size = anim.frame_size;
    }
}

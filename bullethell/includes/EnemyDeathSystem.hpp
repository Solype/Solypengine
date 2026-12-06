#pragma once

#include "Enemy.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/components3d.hpp"
#include "graphics/RenderId.hpp"

// Plays out a killed enemy (see Dying): the first frame it switches it to
// its death clip and gives it the dissolve shader
// (bullethell/shaders/dissolve.fs, through a components3d::Material);
// then drives the dissolve's progress until the corpse is fully gone and
// deleted. dt-driven, so it freezes along with everything else while the
// game is paused.
class EnemyDeathSystem : public ecs::BaseSystem<
    ecs::Components<bullethell::Dying, components3d::SkeletalAnimation, components3d::Material>
> {
public:
    // `dissolve_shader`: the assets::ShaderAsset for dissolve.fs. `deletes`:
    // whether the corpse is deleted here at the end (not on a client: its
    // copy goes when the server deletes the original).
    EnemyDeathSystem(renderer::AssetId dissolve_shader, bool deletes);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    renderer::AssetId _dissolve_shader;
    bool _deletes;
};

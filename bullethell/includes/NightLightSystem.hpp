#pragma once

#include "ArenaControls.hpp"
#include "components/Name.hpp"
#include "ecs/Declare.hpp"
#include "graphics/components3d.hpp"

namespace bullethell {

// Every frame, everywhere: the sun and the fill light follow
// ArenaControls::night (switched by the terminal, or by the server). They
// are the scene's lights named kSunName and kAmbientName. Touched only when
// the night falls or ends: the day's intensities are the scene's own.
SYSTEM(NightLightSystem,
    ecs::Components<ecs::RdComp<ecs::Name>, ecs::RWComp<components3d::Light>>,
    ecs::Resources<DayLight, ArenaControls>)
{
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}

#include "NightLightSystem.hpp"
#include "ecs/Command.hpp"

namespace bullethell {

namespace {

constexpr char const *kSunName = "Sun";
constexpr char const *kAmbientName = "Ambient light";

}

void NightLightSystem::execute(float, Accessor sys, ecs::Command&)
{
    auto controls = sys.resource<ArenaControls>();
    auto day = sys.resource<DayLight>();
    if (!controls.is_valid() || !day.is_valid())
        return;
    bool const night = controls->night;
    if (night == day->night)
        return;
    day->night = night;
    for (auto [entity, light, name] : sys.query<components3d::Light, ecs::Name>()) {
        if (name.value != kSunName && name.value != kAmbientName)
            continue;
        if (night) {
            day->intensity[entity] = light.intensity;
            light.intensity = name.value == kSunName ? 0.08f : 0.12f;
        } else if (auto const found = day->intensity.find(entity); found != day->intensity.end()) {
            light.intensity = found->second;
        }
    }
    if (!night)
        day->intensity.clear();
}

}

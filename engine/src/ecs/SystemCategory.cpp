#include "ecs/SystemCategory.hpp"

const char* ecs::to_string(SystemCategory category)
{
    switch (category) {
        case SystemCategory::Startup:  return "Startup";
        case SystemCategory::Input:    return "Input";
        case SystemCategory::PreTick:  return "PreTick";
        case SystemCategory::Game:     return "Game";
        case SystemCategory::Update:   return "Update";
        case SystemCategory::Graphics: return "Graphics";
        case SystemCategory::Shutdown: return "Shutdown";
    }
    return "Unknown";
}

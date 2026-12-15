#pragma once

#include <string>

namespace ecs {

// What to call an entity in tools (the editor's entity list). Optional,
// nothing in the engine looks entities up by it.
struct Name {
    std::string value;
};

}

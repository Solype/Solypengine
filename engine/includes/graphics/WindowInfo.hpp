#pragma once

#include <string>

namespace renderer {

// Base resource describing the window a renderer backend should open.
// Emplaced by Core before Startup systems run; RaylibInitWindowSystem
// reads it to know what to pass to the backend's window creation call.
struct WindowInfo {
    int width;
    int height;
    std::string title;
};

}

#pragma once

namespace game {

// Game-specific state, registered as a resource just like any engine one —
// resources aren't limited to engine-defined types.
struct Score {
    int value = 0;
};

}

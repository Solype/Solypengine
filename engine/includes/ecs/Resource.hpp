#pragma once

#include <mutex>

namespace ecs {

// A handle to a registry resource, accessible only through operator->.
// Each -> call locks the resource's own mutex for exactly the duration of
// that one method call (the temporary LockedAccess it returns is
// destroyed, releasing the lock, at the end of the full expression) —
// resources are no longer part of the scheduler's conflict-based layering
// (see BaseSystem::get_read_dependencies), so this is what keeps concurrent
// Game systems from corrupting a resource they both touch.
//
// The mutex is recursive, not plain: C++ only guarantees a -> temporary is
// destroyed by the end of its *full expression*, not by the end of its own
// sub-expression, so `f(res->a, res->b)` or `res->x / res->y` holds two
// LockedAccess temporaries on the same resource alive at once, on the same
// thread. A plain mutex self-deadlocks there; a recursive one doesn't.
//
// A sequence of several -> calls is NOT atomic as a whole: another Game
// system can run one of its own -> calls on the same resource in between
// two of yours. If a producer/consumer pair needs to see a consistent
// snapshot (e.g. an Event<T> queue must never be observed half-cleared),
// design the resource's own methods to do the whole thing in one call
// (see ecs::Event<T>::replace) instead of relying on external ordering.
template<typename T>
class Resource {
public:
    class LockedAccess {
    public:
        LockedAccess(T* ptr, std::recursive_mutex& mutex);

        T* operator->() const;

    private:
        T* _ptr;
        std::unique_lock<std::recursive_mutex> _lock;
    };

    Resource(T* ptr, std::recursive_mutex* mutex);

    LockedAccess operator->() const;
    bool is_valid() const;

private:
    T* _ptr;
    std::recursive_mutex* _mutex;
};

}

#include "templates/Resource.tpp"

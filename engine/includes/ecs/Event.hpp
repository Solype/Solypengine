#pragma once

#include <vector>

namespace ecs {

// When the registry clears an event queue — see registry::register_event.
enum class EventScope {
    Tick,  // after every simulation tick (Game category)
    Frame, // once per frame, after Graphics
};

// A simple per-type event queue — one ecs::Event<T> per event payload type
// T, registered once via registry::register_event<T>() and accessed
// through SystemAccessor::event<T>() (declare it in a system's Events<...>
// list). Producing systems call send(); consuming systems iterate read().
//
// Unlike a plain resource, an event queue is reset automatically: the
// registry clears it after every simulation tick, or once per frame after
// Graphics, depending on its EventScope (see registry::register_event).
// No producer needs to remember to clear() itself, and no consumer needs
// to worry about stale events from an earlier tick.
//
// Every access still goes through Resource<Event<T>>::operator->, which
// locks this object's mutex for exactly one call — so if a producer needs
// several calls to compute this frame's events (e.g. several send() calls
// in a loop), a concurrent reader (another Game system with no component
// in common, so not serialized against it — see BaseSystem::get_
// dependencies) could observe it mid-update. Build the frame's events in
// a local container first, then publish them in one call with replace()
// instead, whenever more than one consumer might be reading concurrently.
template<typename T>
class Event {
public:
    void send(T event);

    std::vector<T> const& read() const;

    void clear();
    bool empty() const;

    // Atomically (from any -> caller's point of view) replaces the whole
    // queue in one call.
    void replace(std::vector<T> new_events);

    // Adds several events in one call — for a second producer of the same
    // event type that runs after the one calling replace().
    void append(std::vector<T> more_events);

private:
    std::vector<T> _events;
};

}

#include "templates/Event.tpp"

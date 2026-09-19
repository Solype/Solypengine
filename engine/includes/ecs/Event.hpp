#pragma once

#include <utility>
#include <vector>

namespace ecs {

// A simple per-type event queue, meant to be registered as a resource —
// one ecs::Event<T> per event type T (registry::emplace_resource<Event<T>>()).
// Producing systems declare Resources<Event<T>> and call send(); consuming
// systems declare the same and iterate read().
//
// Nothing clears the queue automatically: call clear() once per frame, at
// whatever point in the frame makes sense for that event type (typically
// right before the systems that produce it run), otherwise events pile up
// across frames.
//
// Every access goes through Resource<T>::operator->, which locks this
// object's mutex for exactly one call — so if a producer needs several
// calls to compute this frame's events (e.g. clear(), then send() in a
// loop), a concurrent reader (another Game system with no component in
// common, so no longer serialized against it — see BaseSystem::get_
// dependencies) could observe it mid-update. Build the frame's events in
// a local container first, then publish them in one call with replace()
// instead, whenever more than one consumer might be reading concurrently.
template<typename T>
class Event {
public:
    void send(T event) { _events.push_back(std::move(event)); }

    std::vector<T> const& read() const { return _events; }

    void clear() { _events.clear(); }
    bool empty() const { return _events.empty(); }

    // Atomically (from any -> caller's point of view) replaces the whole
    // queue in one call.
    void replace(std::vector<T> new_events) { _events = std::move(new_events); }

private:
    std::vector<T> _events;
};

}

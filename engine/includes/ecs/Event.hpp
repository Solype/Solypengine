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
template<typename T>
class Event {
public:
    void send(T event) { _events.push_back(std::move(event)); }

    std::vector<T> const& read() const { return _events; }

    void clear() { _events.clear(); }
    bool empty() const { return _events.empty(); }

private:
    std::vector<T> _events;
};

}

#pragma once

#include "components/Transform.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include "input/PlayerInput.hpp"
#include "net/Protocol.hpp"
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

// Replication (NetworkPlan.md, stages 2 to 4): every tick, the server
// records the state of every entity it marks net::Replicated, and sends
// each client what changed since the last tick that client acknowledged
// (a delta: changed components, deleted entities), or everything when it
// acknowledged none the server still remembers. Clients rebuild each
// tick's state from those, acknowledge it, and play the ticks back a
// little late, so they always hold the next one: components that can be
// (ecs::Transform) are blended between two ticks, the rest switch at each
// tick. The game decides what is sent: it registers each component type
// with an explicit id and its (de)serialization, on both sides, in the
// same way.
//
// Messages: the first byte of every message is its kind. Kinds below
// kFirstGameMessage belong to the engine (snapshots, inputs, acks) and
// are consumed by the network plugin; the others reach the game as
// net::Message events.
namespace net {

inline constexpr std::uint8_t kSnapshotMessage = 1;
inline constexpr std::uint8_t kInputMessage = 2;
// Client to server: the newest tick it rebuilt whole, which the server's
// next deltas to it can start from.
inline constexpr std::uint8_t kSnapshotAckMessage = 3;
// Client to server: its last inputs, one for each tick (InputBuffer).
inline constexpr std::uint8_t kInputsMessage = 4;
inline constexpr std::uint8_t kFirstGameMessage = 16;

// Component. Server: replicate this entity (`id` is given by the
// Replication resource, leave it 0). Client: this entity is the copy of
// server entity `id`.
struct Replicated {
    std::uint32_t id = 0;
};

// Component, replicated with every entity: which client controls it (its
// inputs drive the entity on the server). 0: nobody, or the host.
struct Owner {
    ClientId client = 0;
};

// Component, client only: this local entity (the player, its camera
// attached) stands for the replicated entity the server gives this
// client: that entity's state is written onto it, instead of creating a
// copy. Its input::PlayerInput is what the client sends to the server.
struct LocalAvatar {};

// Component, for a game that predicts its player: every input counts, once.
// On the client's LocalAvatar, its last inputs are sent at every tick, so a
// lost packet loses none. On the server's entity for that client, they wait
// here and each tick takes one: the same steps on both sides. Without it, the
// server only knows the newest input.
struct InputBuffer {
    // Sent again that many times.
    static constexpr std::size_t kRepeated = 8;
    // Waiting before the first is taken, for those that come late; past the
    // most, two are taken as one.
    static constexpr std::size_t kCushion = 2;
    static constexpr std::size_t kMost = 6;

    std::deque<input::PlayerInput> inputs;
    std::uint32_t newest = 0;
    bool flowing = false;

    // Client: `input`, of the tick it has.
    void sample(input::PlayerInput const& input);
    // Server: those not known yet, oldest first.
    void receive(std::vector<input::PlayerInput> const& received);
    // Server: the input of this tick. Nothing if none came in time: the last
    // one goes on.
    std::optional<input::PlayerInput> next();
};

// Resource a game emplaces (on server and client alike) to replicate
// entities, then fills with add<T>() in its on_init. Owned by the game:
// unloading the game removes it, and the functions it holds with it.
class Replication {
public:
    // How a component goes on the wire: `write` appends it, `read` reads
    // it back into a value (the entity's current one if it has it, else a
    // default one), false if the bytes don't make sense.
    template<typename T>
    using Writer = std::function<void(T const&, ByteWriter&)>;
    template<typename T>
    using Reader = std::function<bool(ByteReader&, T&)>;
    // How a client shows a component between two ticks: `out` (the
    // entity's) becomes `from` blended toward `to` by `t`, in [0, 1].
    template<typename T>
    using Blend = std::function<void(T const& from, T const& to, float t, T& out)>;

    // Ticks the server remembers (what a delta can start from) and a
    // client keeps (what a delta can start from, and what it plays back).
    static constexpr std::uint32_t kHistoryTicks = 64;

    // Replicates component T under `id`: the same id and the same
    // functions on both sides. T must be registered in the registry. With
    // `blend`, clients blend it between ticks (present()); ecs::Transform
    // is blended with blend_transform unless another is given.
    template<typename T>
    void add(std::uint16_t id, Writer<T> write, Reader<T> read, Blend<T> blend = {});

    // The LocalAvatar keeps its own: what the client predicts. The game
    // corrects it, from something else it replicates.
    void keep_local(std::uint16_t id);

    // --- Server --- //

    // Gives an id to every Replicated entity still at 0.
    void assign_ids(ecs::registry& reg);
    // Records `tick`: every Replicated entity (ids assigned first) with its
    // Owner and registered components, what snapshot_for() sends next. A
    // tick not after the last one recorded starts the history over (every
    // client then gets everything).
    void capture(ecs::registry& reg, std::uint32_t tick);
    // The snapshot messages of the tick last captured, for `client`: a
    // delta against the newest tick it acknowledged that is still
    // remembered, else everything. Each under Connection::kMaxMessageSize,
    // at most 255 (entities past that are left out of the capture). Valid
    // until the next capture().
    std::vector<Bytes> const& snapshot_for(ClientId client);
    // capture(), then everything (what a client that acknowledged nothing
    // gets). An empty world still gives one message (so clients delete
    // their copies).
    std::vector<Bytes> write_snapshot(ecs::registry& reg, std::uint32_t tick);
    // `client` rebuilt `tick` (its kSnapshotAckMessage). Acks of ticks not
    // captured, or older than one already acknowledged, are ignored.
    void acknowledge(ClientId client, std::uint32_t tick);
    // `client` left, or is new: it gets everything next.
    void forget(ClientId client);

    // --- Client --- //

    // Keeps a snapshot message (one part of a tick's snapshot), received
    // at `now` (seconds). A tick whose parts all arrived is rebuilt, from
    // the tick it is a delta against, and kept for a while. Parts of ticks
    // older than the newest rebuilt, of deltas against a tick not kept, or
    // malformed, are dropped.
    void receive_snapshot(std::span<std::uint8_t const> message, double now = 0.0);
    // Newest tick rebuilt, what the client acknowledges (0 before any).
    std::uint32_t received_tick() const { return _received_tick; }
    // Applies the newest tick rebuilt, if it's newer than the last one
    // applied: creates, updates and deletes the copies, binds the entity
    // owned by `me` to the LocalAvatar. true if one was applied.
    bool apply(ecs::registry& reg, ClientId me);
    // Plays the ticks back, a little behind the newest: applies (as
    // apply() does) the newest tick at or before the playback time, then
    // blends the blended components of its entities toward the next tick.
    // Call it every frame, with `now` in seconds and the server's tick
    // length. `delay`: how far behind the newest tick to play, in seconds;
    // < 0 adapts it to how the snapshots arrive (the gap between two, plus
    // their jitter). true if a tick was applied.
    bool present(ecs::registry& reg, ClientId me, double now, double tick_seconds, double delay = -1.0);
    // The delay present() played with last, in seconds.
    double playback_delay() const { return _delay; }
    // What is on the client's screen, in the server's ticks: between two, as
    // present() blends them. 0 before any. For the server to judge a shot on
    // what its player saw.
    double presented_tick() const;

    // --- Both --- //

    // The local entity for network id `id`.
    std::optional<ecs::entity> find(std::uint32_t id) const;
    // Client: tick of the last snapshot applied (0 before the first).
    std::uint32_t applied_tick() const { return _applied_tick; }
    // Replicated entities known (server: in the last capture).
    std::size_t entity_count() const { return _entities.size(); }
    // Server: bytes of snapshots given for the tick last captured, every
    // client together. Client: size of the last snapshot rebuilt.
    std::size_t last_snapshot_bytes() const { return _last_snapshot_bytes; }

private:
    struct Entry {
        std::uint16_t id;
        bool local = false; // keep_local
        std::function<bool(ecs::registry&, ecs::entity, ByteWriter&)> write;
        std::function<bool(ecs::registry&, ecs::entity, ByteReader&)> read;
        std::function<void(ecs::registry&, ecs::entity)> remove;
        // Empty unless blended: reads `from` and `to`, sets their blend.
        std::function<void(ecs::registry&, ecs::entity, std::span<std::uint8_t const> from,
            std::span<std::uint8_t const> to, float t)> blend;
    };

    // One tick of the replicated world: its entities, sorted by id, with
    // their components as written (type, then bytes in `data`).
    struct State {
        struct Component {
            std::uint16_t type = 0;
            std::uint32_t offset = 0;
            std::uint32_t length = 0;
        };
        struct Entity {
            std::uint32_t id = 0;
            ClientId owner = 0;
            std::uint32_t first = 0; // in `components`
            std::uint32_t count = 0;
        };
        std::vector<Entity> entities;
        std::vector<Component> components;
        Bytes data;

        Entity const* find(std::uint32_t id) const;
        std::span<std::uint8_t const> bytes(Component const& component) const;
        std::span<Component const> components_of(Entity const& entity) const;
        // Appends a component to the entity last pushed.
        void add_component(std::uint16_t type, std::span<std::uint8_t const> bytes);
    };

    // A tick a client rebuilt, and when it was complete.
    struct Received {
        State state;
        double time = 0.0;
    };

    struct Partial {
        std::uint32_t baseline = 0;
        std::uint8_t flags = 0;
        std::uint8_t count = 0;
        std::uint8_t received = 0;
        std::vector<Bytes> parts;
    };

    Entry const* entry(std::uint16_t id) const;
    // The messages bringing a client from `baseline` (nullptr: nothing) to
    // `state`; empty if they'd need more than 255.
    std::vector<Bytes> encode(State const& state, std::uint32_t tick, State const* baseline,
        std::uint32_t baseline_tick) const;
    void rebuild(std::uint32_t tick, Partial const& partial, double now);
    void apply_state(ecs::registry& reg, ClientId me, State const& state, std::uint32_t tick);
    void blend(ecs::registry& reg, State const& from, State const& to, float t);

    std::vector<Entry> _entries;
    std::unordered_map<std::uint32_t, ecs::entity> _entities;
    std::size_t _last_snapshot_bytes = 0;

    // Server.
    std::uint32_t _next_id = 1;
    std::map<std::uint32_t, State> _history;
    bool _has_captured = false;
    std::uint32_t _captured_tick = 0;
    std::unordered_map<ClientId, std::uint32_t> _acked;
    // The captured tick's messages, by baseline (-1: everything).
    std::map<std::int64_t, std::vector<Bytes>> _encoded;
    bool _warned_full = false;

    // Client.
    std::map<std::uint32_t, Partial> _partial;
    std::map<std::uint32_t, Received> _received;
    bool _has_received = false;
    std::uint32_t _received_tick = 0;
    bool _has_applied = false;
    std::uint32_t _applied_tick = 0;
    // Playback: the time it shows, in server ticks, and when it last moved.
    bool _playing = false;
    double _play_tick = 0.0;
    double _last_present = 0.0;
    double _delay = 0.0;
};

// ecs::Transform: flags, position, then the rotation (smallest three
// components, 15 bits each) and the scale unless they're the identity:
// 13 bytes when it's only a position, 19 with a rotation, one more for what
// was teleported once (Transform::teleport), which is never blended across.
void write_transform(ecs::Transform const& transform, ByteWriter& out);
bool read_transform(ByteReader& in, ecs::Transform& transform);
// Positions and scales blended linearly, rotations along the shortest arc.
void blend_transform(ecs::Transform const& from, ecs::Transform const& to, float t, ecs::Transform& out);

template<typename T>
void Replication::add(std::uint16_t id, Writer<T> write, Reader<T> read, Blend<T> blend)
{
    if constexpr (std::is_same_v<T, ecs::Transform>)
        if (!blend)
            blend = blend_transform;

    Entry entry;
    entry.id = id;
    entry.write = [write](ecs::registry& reg, ecs::entity e, ByteWriter& out) {
        auto& components = reg.get_components<T>();
        if (!components.contains(e))
            return false;
        write(*components[e], out);
        return true;
    };
    entry.read = [read](ecs::registry& reg, ecs::entity e, ByteReader& in) {
        auto& components = reg.get_components<T>();
        T value = components.contains(e) ? *components[e] : T {};
        if (!read(in, value))
            return false;
        if (components.contains(e))
            *components[e] = std::move(value);
        else
            reg.emplace_component<T>(e, std::move(value));
        return true;
    };
    entry.remove = [](ecs::registry& reg, ecs::entity e) {
        if (reg.get_components<T>().contains(e))
            reg.remove_component<T>(e);
    };
    if (blend) {
        entry.blend = [read, blend](ecs::registry& reg, ecs::entity e, std::span<std::uint8_t const> from_bytes,
                          std::span<std::uint8_t const> to_bytes, float t) {
            auto& components = reg.get_components<T>();
            if (!components.contains(e))
                return;
            T from = *components[e];
            T to = from;
            ByteReader from_in(from_bytes);
            ByteReader to_in(to_bytes);
            if (read(from_in, from) && read(to_in, to))
                blend(from, to, t, *components[e]);
        };
    }
    _entries.push_back(std::move(entry));
}

// A component with nothing in it (a marker): writes nothing, reads nothing.
template<typename T>
void write_nothing(T const&, ByteWriter&) {}
template<typename T>
bool read_nothing(ByteReader&, T&) { return true; }

// The client's input message: buttons and axes of input::PlayerInput,
// sampled at `tick`.
Bytes write_input(input::PlayerInput const& input, std::uint32_t tick);
// false if it isn't a well-formed input message.
bool read_input(std::span<std::uint8_t const> message, input::PlayerInput& input, std::uint32_t& tick);

// Those of an InputBuffer, oldest first (kInputsMessage). Their ticks follow
// each other.
Bytes write_inputs(std::deque<input::PlayerInput> const& inputs);
bool read_inputs(std::span<std::uint8_t const> message, std::vector<input::PlayerInput>& inputs);

// The client's acknowledgement of a rebuilt tick (kSnapshotAckMessage).
Bytes write_snapshot_ack(std::uint32_t tick);
bool read_snapshot_ack(std::span<std::uint8_t const> message, std::uint32_t& tick);

}

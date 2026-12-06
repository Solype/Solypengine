#pragma once

#include "components/Transform.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include "input/PlayerInput.hpp"
#include "net/Protocol.hpp"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

// Replication (NetworkPlan.md, stage 2): the server sends the state of
// every entity it marks net::Replicated, in full, every tick; clients
// create, update and delete their copies to match. The game decides what
// is sent: it registers each component type with an explicit id and its
// (de)serialization, on both sides, in the same way.
//
// Messages: the first byte of every message is its kind. Kinds below
// kFirstGameMessage belong to the engine (snapshots, inputs) and are
// consumed by the network plugin; the others reach the game as
// net::Message events.
namespace net {

inline constexpr std::uint8_t kSnapshotMessage = 1;
inline constexpr std::uint8_t kInputMessage = 2;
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

    // Replicates component T under `id`: the same id and the same
    // functions on both sides. T must be registered in the registry.
    template<typename T>
    void add(std::uint16_t id, Writer<T> write, Reader<T> read);

    // --- Server --- //

    // Gives an id to every Replicated entity still at 0.
    void assign_ids(ecs::registry& reg);
    // Every Replicated entity (ids assigned first) with its Owner and
    // registered components, as snapshot messages for `tick`: as many as
    // needed to stay under Connection::kMaxMessageSize, at most 255. An
    // empty world still gives one (so clients delete their copies).
    std::vector<Bytes> write_snapshot(ecs::registry& reg, std::uint32_t tick);

    // --- Client --- //

    // Keeps a snapshot message (one part of a tick's snapshot). Parts of
    // ticks already applied, or malformed, are dropped.
    void receive_snapshot(std::span<std::uint8_t const> message);
    // Applies the newest snapshot whose parts all arrived, if it's newer
    // than the last one applied: creates, updates and deletes the copies,
    // binds the entity owned by `me` to the LocalAvatar. true if one was
    // applied. Parts of older ticks are dropped.
    bool apply(ecs::registry& reg, ClientId me);

    // --- Both --- //

    // The local entity for network id `id`.
    std::optional<ecs::entity> find(std::uint32_t id) const;
    // Client: tick of the last snapshot applied (0 before the first).
    std::uint32_t applied_tick() const { return _applied_tick; }
    // Replicated entities known (server: in the last snapshot written).
    std::size_t entity_count() const { return _entities.size(); }
    // Size of the last snapshot written (server) or applied (client).
    std::size_t last_snapshot_bytes() const { return _last_snapshot_bytes; }

private:
    struct Entry {
        std::uint16_t id;
        std::function<bool(ecs::registry&, ecs::entity, ByteWriter&)> write;
        std::function<bool(ecs::registry&, ecs::entity, ByteReader&)> read;
        std::function<void(ecs::registry&, ecs::entity)> remove;
    };

    struct Partial {
        std::uint8_t count = 0;
        std::uint8_t received = 0;
        std::vector<Bytes> parts;
    };

    Entry const* entry(std::uint16_t id) const;

    std::vector<Entry> _entries;
    std::uint32_t _next_id = 1;
    std::unordered_map<std::uint32_t, ecs::entity> _entities;
    std::map<std::uint32_t, Partial> _partial;
    bool _has_applied = false;
    std::uint32_t _applied_tick = 0;
    std::size_t _last_snapshot_bytes = 0;
};

template<typename T>
void Replication::add(std::uint16_t id, Writer<T> write, Reader<T> read)
{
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
    _entries.push_back(std::move(entry));
}

// ecs::Transform as position, rotation and scale (40 bytes).
void write_transform(ecs::Transform const& transform, ByteWriter& out);
bool read_transform(ByteReader& in, ecs::Transform& transform);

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

}

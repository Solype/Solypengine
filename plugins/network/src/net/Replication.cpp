#include "net/Replication.hpp"
#include "net/Connection.hpp"
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace net {

namespace {

// u8 kind, u32 tick, u8 part, u8 part count, u16 entity count.
constexpr std::size_t kSnapshotHeader = 9;
// Partial snapshots kept while their other parts are on the way.
constexpr std::size_t kMaxPartialTicks = 8;

struct ComponentState {
    std::uint16_t type;
    std::span<std::uint8_t const> data;
};

struct EntityState {
    std::uint32_t id;
    ClientId owner;
    std::vector<ComponentState> components;
};

bool finite(float value)
{
    return std::isfinite(value);
}

}

Replication::Entry const* Replication::entry(std::uint16_t id) const
{
    for (auto const& e : _entries)
        if (e.id == id)
            return &e;
    return nullptr;
}

void Replication::assign_ids(ecs::registry& reg)
{
    auto& replicated = reg.get_components<Replicated>();
    for (auto index : replicated.used_indices())
        if (replicated[index]->id == 0)
            replicated[index]->id = _next_id++;
}

std::vector<Bytes> Replication::write_snapshot(ecs::registry& reg, std::uint32_t tick)
{
    assign_ids(reg);
    _entities.clear();

    auto& replicated = reg.get_components<Replicated>();
    auto& owners = reg.get_components<Owner>();

    std::vector<Bytes> blobs;
    for (auto index : replicated.used_indices()) {
        ecs::entity const e(index);
        std::uint32_t const id = replicated[index]->id;
        _entities.insert_or_assign(id, e);

        Bytes blob;
        ByteWriter out(blob);
        out.u32(id);
        out.u16(owners.contains(e) ? owners[e]->client : 0);
        std::size_t const count_at = blob.size();
        out.u8(0);
        std::uint8_t count = 0;
        for (auto const& entry : _entries) {
            std::size_t const start = blob.size();
            out.u16(entry.id);
            out.u16(0);
            if (!entry.write(reg, e, out)) {
                blob.resize(start);
                continue;
            }
            std::size_t const length = blob.size() - start - 4;
            if (length > 0xFFFF || count == 0xFF) {
                blob.resize(start);
                continue;
            }
            blob[start + 2] = static_cast<std::uint8_t>(length);
            blob[start + 3] = static_cast<std::uint8_t>(length >> 8);
            ++count;
        }
        blob[count_at] = count;
        if (blob.size() > Connection::kMaxMessageSize - kSnapshotHeader) {
            std::fprintf(stderr, "network: entity %u too large to replicate (%zu bytes)\n", id, blob.size());
            continue;
        }
        blobs.push_back(std::move(blob));
    }

    std::vector<Bytes> messages;
    std::vector<std::uint16_t> counts;
    auto start_message = [&] {
        messages.emplace_back();
        counts.push_back(0);
        ByteWriter out(messages.back());
        out.u8(kSnapshotMessage);
        out.u32(tick);
        out.u8(0); // part, patched below
        out.u8(0); // part count
        out.u16(0); // entity count
    };
    start_message();
    for (auto const& blob : blobs) {
        if (messages.back().size() + blob.size() > Connection::kMaxMessageSize) {
            if (messages.size() == 255) {
                std::fprintf(stderr, "network: snapshot too large, %zu entities left out\n",
                    blobs.size() - static_cast<std::size_t>(&blob - blobs.data()));
                break;
            }
            start_message();
        }
        messages.back().insert(messages.back().end(), blob.begin(), blob.end());
        ++counts.back();
    }

    _last_snapshot_bytes = 0;
    for (std::size_t i = 0; i < messages.size(); ++i) {
        Bytes& message = messages[i];
        message[5] = static_cast<std::uint8_t>(i);
        message[6] = static_cast<std::uint8_t>(messages.size());
        message[7] = static_cast<std::uint8_t>(counts[i]);
        message[8] = static_cast<std::uint8_t>(counts[i] >> 8);
        _last_snapshot_bytes += message.size();
    }
    return messages;
}

void Replication::receive_snapshot(std::span<std::uint8_t const> message)
{
    ByteReader in(message);
    std::uint8_t const kind = in.u8();
    std::uint32_t const tick = in.u32();
    std::uint8_t const part = in.u8();
    std::uint8_t const count = in.u8();
    if (!in.ok() || kind != kSnapshotMessage || count == 0 || part >= count)
        return;
    if (_has_applied && tick <= _applied_tick)
        return;

    Partial& partial = _partial[tick];
    if (partial.count == 0) {
        partial.count = count;
        partial.parts.resize(count);
    } else if (partial.count != count) {
        return;
    }
    if (!partial.parts[part].empty())
        return;
    partial.parts[part].assign(message.begin(), message.end());
    ++partial.received;

    while (_partial.size() > kMaxPartialTicks)
        _partial.erase(_partial.begin());
}

bool Replication::apply(ecs::registry& reg, ClientId me)
{
    auto complete = _partial.end();
    for (auto it = _partial.begin(); it != _partial.end(); ++it)
        if (it->second.received == it->second.count)
            complete = it;
    if (complete == _partial.end())
        return false;

    std::uint32_t const tick = complete->first;
    Partial const partial = std::move(complete->second);
    _partial.erase(_partial.begin(), std::next(complete));

    // Parse every part before changing anything: a malformed snapshot is
    // dropped whole.
    std::vector<EntityState> states;
    std::size_t bytes = 0;
    for (auto const& part : partial.parts) {
        bytes += part.size();
        ByteReader in(part);
        in.bytes(kSnapshotHeader - 2);
        std::uint16_t const entities = in.u16();
        for (std::uint16_t i = 0; i < entities && in.ok(); ++i) {
            EntityState state;
            state.id = in.u32();
            state.owner = in.u16();
            std::uint8_t const components = in.u8();
            for (std::uint8_t c = 0; c < components && in.ok(); ++c) {
                std::uint16_t const type = in.u16();
                std::uint16_t const length = in.u16();
                state.components.push_back({ type, in.bytes(length) });
            }
            states.push_back(std::move(state));
        }
        if (!in.ok() || in.remaining() != 0)
            return false;
    }

    _has_applied = true;
    _applied_tick = tick;
    _last_snapshot_bytes = bytes;

    std::unordered_set<std::uint32_t> in_snapshot;
    for (auto const& state : states)
        in_snapshot.insert(state.id);

    std::unordered_set<std::uint32_t> seen;
    for (auto const& state : states) {
        if (state.id == 0 || !seen.insert(state.id).second)
            continue;

        auto& replicated = reg.get_components<Replicated>();
        std::optional<ecs::entity> local;
        if (auto it = _entities.find(state.id); it != _entities.end()
            && reg.is_entity_valid(it->second) && replicated.contains(it->second)
            && replicated[it->second]->id == state.id)
            local = it->second;

        if (!local && me != 0 && state.owner == me) {
            // Ours: onto the LocalAvatar, unless it already stands for
            // another of our entities in this same snapshot.
            auto const& avatars = reg.get_components<LocalAvatar>().used_indices();
            if (!avatars.empty()) {
                ecs::entity const avatar(avatars.front());
                bool const taken = replicated.contains(avatar) && replicated[avatar]->id != state.id
                    && in_snapshot.contains(replicated[avatar]->id);
                if (!taken)
                    local = avatar;
            }
        }
        if (!local)
            local = reg.create_entity();
        _entities.insert_or_assign(state.id, *local);

        ecs::entity const e = *local;
        if (reg.get_components<Replicated>().contains(e))
            reg.get_components<Replicated>()[e]->id = state.id;
        else
            reg.emplace_component<Replicated>(e, Replicated { state.id });
        if (reg.get_components<Owner>().contains(e))
            reg.get_components<Owner>()[e]->client = state.owner;
        else
            reg.emplace_component<Owner>(e, Owner { state.owner });

        for (auto const& registered : _entries) {
            ComponentState const* found = nullptr;
            for (auto const& component : state.components)
                if (component.type == registered.id)
                    found = &component;
            if (!found) {
                registered.remove(reg, e);
                continue;
            }
            ByteReader in(found->data);
            registered.read(reg, e, in);
        }
    }

    // Gone from the server: deleted here too, except the LocalAvatar,
    // which only stops standing for it.
    for (auto it = _entities.begin(); it != _entities.end();) {
        if (seen.contains(it->first)) {
            ++it;
            continue;
        }
        ecs::entity const e = it->second;
        auto& replicated = reg.get_components<Replicated>();
        bool const still_that_copy = reg.is_entity_valid(e) && replicated.contains(e) && replicated[e]->id == it->first;
        if (still_that_copy) {
            if (reg.get_components<LocalAvatar>().contains(e))
                reg.remove_component<Replicated>(e);
            else
                reg.delete_entity(e);
        }
        it = _entities.erase(it);
    }
    return true;
}

std::optional<ecs::entity> Replication::find(std::uint32_t id) const
{
    auto it = _entities.find(id);
    if (it == _entities.end())
        return std::nullopt;
    return it->second;
}

void write_transform(ecs::Transform const& transform, ByteWriter& out)
{
    Vec3 const position = transform.get_local_position();
    Quat const rotation = transform.get_local_rotation();
    Vec3 const scale = transform.get_local_scale();
    for (float v : { position.x, position.y, position.z, rotation.w, rotation.x, rotation.y, rotation.z, scale.x, scale.y, scale.z })
        out.f32(v);
}

bool read_transform(ByteReader& in, ecs::Transform& transform)
{
    float v[10];
    for (float& value : v)
        value = in.f32();
    if (!in.ok() || in.remaining() != 0)
        return false;
    for (float value : v)
        if (!finite(value))
            return false;
    transform.set_local_position({ v[0], v[1], v[2] });
    transform.set_local_rotation(Quat { v[3], v[4], v[5], v[6] });
    transform.set_local_scale({ v[7], v[8], v[9] });
    return true;
}

Bytes write_input(input::PlayerInput const& input, std::uint32_t tick)
{
    Bytes message;
    ByteWriter out(message);
    out.u8(kInputMessage);
    out.u32(tick);
    out.u32(input.buttons);
    out.u8(static_cast<std::uint8_t>(input.axes.size()));
    for (float axis : input.axes)
        out.f32(axis);
    return message;
}

bool read_input(std::span<std::uint8_t const> message, input::PlayerInput& input, std::uint32_t& tick)
{
    ByteReader in(message);
    if (in.u8() != kInputMessage)
        return false;
    std::uint32_t const sampled = in.u32();
    std::uint32_t const buttons = in.u32();
    if (in.u8() != input.axes.size())
        return false;
    std::array<float, input::PlayerInput::kAxisCount> axes {};
    for (float& axis : axes)
        axis = in.f32();
    if (!in.ok() || in.remaining() != 0)
        return false;
    for (float axis : axes)
        if (!finite(axis))
            return false;
    tick = sampled;
    input.buttons = buttons;
    input.axes = axes;
    return true;
}

}

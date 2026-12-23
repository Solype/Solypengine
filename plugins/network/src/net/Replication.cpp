#include "net/Replication.hpp"
#include "net/Connection.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace net {

namespace {

// u8 kind, u32 tick, u32 baseline, u8 flags, u8 part, u8 part count,
// u16 record count.
constexpr std::size_t kSnapshotHeader = 14;
constexpr std::size_t kPartAt = 10;
constexpr std::size_t kRecordCountAt = 12;
// Header flag: a delta against the tick `baseline`. Without it, the
// message holds every entity (the others are gone).
constexpr std::uint8_t kDelta = 1;

// A record: u32 id, u8 flags, [u16 owner], u8 count, that many
// components, [u8 count, that many u16 types it lost]. A component: u16
// type, its length (u8, or kLongLength then u16), its bytes. In a delta,
// only the entities and components that changed are there.
constexpr std::uint8_t kGone = 1;         // deleted: nothing follows
constexpr std::uint8_t kOwnerFollows = 2; // else as before (0 if new)
constexpr std::uint8_t kDropsFollow = 4;  // the components it lost
constexpr std::uint8_t kRecordFlags = kGone | kOwnerFollows | kDropsFollow;
constexpr std::size_t kLongLength = 255;

// Partial snapshots kept while their other parts are on the way.
constexpr std::size_t kMaxPartialTicks = 8;

// Playback: further than this from where it should be, it jumps there;
// closer, it drifts back over about this long; never more behind than
// kMaxDelay.
constexpr double kResyncTicks = 8.0;
constexpr double kSettleSeconds = 0.5;
constexpr double kMaxDelay = 0.3;

// Transform flags.
constexpr std::uint8_t kRotated = 1;
constexpr std::uint8_t kUniformScale = 2;
constexpr std::uint8_t kScaled = 4;
constexpr std::uint8_t kTeleported = 8;
// The three smallest components of a unit quaternion are within
// +/-1/sqrt(2); each is sent on 15 bits.
constexpr float kQuatRange = 0.70710678f;
constexpr float kQuatSteps = 32767.0f;

bool finite(float value)
{
    return std::isfinite(value);
}

std::size_t component_size(std::size_t length)
{
    return 2 + (length < kLongLength ? 1 : 3) + length;
}

}

// --- State --- //

Replication::State::Entity const* Replication::State::find(std::uint32_t id) const
{
    auto it = std::lower_bound(entities.begin(), entities.end(), id,
        [](Entity const& entity, std::uint32_t value) { return entity.id < value; });
    return it != entities.end() && it->id == id ? &*it : nullptr;
}

std::span<std::uint8_t const> Replication::State::bytes(Component const& component) const
{
    return std::span<std::uint8_t const>(data).subspan(component.offset, component.length);
}

std::span<Replication::State::Component const> Replication::State::components_of(Entity const& entity) const
{
    return std::span<Component const>(components).subspan(entity.first, entity.count);
}

void Replication::State::add_component(std::uint16_t type, std::span<std::uint8_t const> bytes)
{
    components.push_back({ type, static_cast<std::uint32_t>(data.size()), static_cast<std::uint32_t>(bytes.size()) });
    data.insert(data.end(), bytes.begin(), bytes.end());
    ++entities.back().count;
}

Replication::Entry const* Replication::entry(std::uint16_t id) const
{
    for (auto const& e : _entries)
        if (e.id == id)
            return &e;
    return nullptr;
}

// --- Server --- //

void Replication::keep_local(std::uint16_t id)
{
    for (Entry& entry : _entries)
        if (entry.id == id)
            entry.local = true;
}

void Replication::assign_ids(ecs::registry& reg)
{
    auto& replicated = reg.get_components<Replicated>();
    for (auto index : replicated.used_indices())
        if (replicated[index]->id == 0)
            replicated[index]->id = _next_id++;
}

void Replication::capture(ecs::registry& reg, std::uint32_t tick)
{
    assign_ids(reg);
    if (_has_captured && tick <= _captured_tick) {
        // Time went back (a new game): nothing remembered still holds.
        _history.clear();
        _acked.clear();
    }
    _entities.clear();
    _encoded.clear();
    _last_snapshot_bytes = 0;

    auto& replicated = reg.get_components<Replicated>();
    auto& owners = reg.get_components<Owner>();
    std::vector<std::pair<std::uint32_t, ecs::entity>> order;
    for (auto index : replicated.used_indices())
        order.emplace_back(replicated[index]->id, reg.entity_from_index(index));
    std::sort(order.begin(), order.end(), [](auto const& a, auto const& b) { return a.first < b.first; });

    // Packs the entities as the full snapshot will, to leave out what
    // wouldn't fit in it: then every capture can be sent whole.
    State state;
    std::size_t parts = 1;
    std::size_t part_size = kSnapshotHeader;
    bool full = false;
    for (std::size_t k = 0; k < order.size(); ++k) {
        auto const [id, e] = order[k];
        if (!state.entities.empty() && state.entities.back().id == id)
            continue;
        ClientId const owner = owners.contains(e) ? owners[e]->client : 0;
        std::size_t const first = state.components.size();
        std::size_t const data_at = state.data.size();
        state.entities.push_back({ id, owner, static_cast<std::uint32_t>(first), 0 });
        std::size_t record = 4 + 1 + (owner != 0 ? 2 : 0) + 1;
        for (auto const& entry : _entries) {
            std::size_t const start = state.data.size();
            ByteWriter out(state.data);
            if (!entry.write(reg, e, out))
                continue;
            std::size_t const length = state.data.size() - start;
            if (length > 0xFFFF || state.entities.back().count == 0xFF) {
                state.data.resize(start);
                continue;
            }
            state.components.push_back({ entry.id, static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(length) });
            ++state.entities.back().count;
            record += component_size(length);
        }

        bool const fits = record <= Connection::kMaxMessageSize - kSnapshotHeader;
        if (fits && part_size + record > Connection::kMaxMessageSize) {
            if (parts == 255) {
                full = true;
            } else {
                ++parts;
                part_size = kSnapshotHeader;
            }
        }
        if (!fits || full) {
            state.entities.pop_back();
            state.components.resize(first);
            state.data.resize(data_at);
            if (!fits)
                std::fprintf(stderr, "network: entity %u too large to replicate (%zu bytes)\n", id, record);
            if (full) {
                if (!_warned_full)
                    std::fprintf(stderr, "network: snapshot too large, %zu entities left out\n", order.size() - k);
                _warned_full = true;
                break;
            }
            continue;
        }
        part_size += record;
        _entities.insert_or_assign(id, e);
    }

    _history.insert_or_assign(tick, std::move(state));
    _has_captured = true;
    _captured_tick = tick;
    while (_history.begin()->first + kHistoryTicks < tick)
        _history.erase(_history.begin());
}

std::vector<Bytes> Replication::encode(State const& state, std::uint32_t tick, State const* baseline,
    std::uint32_t baseline_tick) const
{
    std::vector<Bytes> messages;
    std::vector<std::uint16_t> counts;
    auto start_message = [&] {
        messages.emplace_back();
        counts.push_back(0);
        ByteWriter out(messages.back());
        out.u8(kSnapshotMessage);
        out.u32(tick);
        out.u32(baseline ? baseline_tick : 0);
        out.u8(baseline ? kDelta : 0);
        out.u8(0); // part, patched below
        out.u8(0); // part count
        out.u16(0); // record count
    };
    start_message();

    Bytes record;
    auto push = [&] {
        if (messages.back().size() + record.size() > Connection::kMaxMessageSize) {
            if (messages.size() == 255)
                return false;
            start_message();
        }
        messages.back().insert(messages.back().end(), record.begin(), record.end());
        ++counts.back();
        return true;
    };

    // The record bringing `old` (nullptr: nothing) to `entity`; false if
    // there's nothing to say.
    std::vector<State::Component const*> changed;
    std::vector<std::uint16_t> dropped;
    auto write_entity = [&](State::Entity const& entity, State::Entity const* old) {
        auto const components = state.components_of(entity);
        auto const old_components = old ? baseline->components_of(*old) : std::span<State::Component const> {};
        changed.clear();
        dropped.clear();
        for (auto const& component : components) {
            bool same = false;
            for (auto const& before : old_components)
                if (before.type == component.type) {
                    same = std::ranges::equal(state.bytes(component), baseline->bytes(before));
                    break;
                }
            if (!same)
                changed.push_back(&component);
        }
        for (auto const& before : old_components)
            if (std::ranges::none_of(components, [&](auto const& c) { return c.type == before.type; }))
                dropped.push_back(before.type);
        bool const owner_changed = old ? old->owner != entity.owner : entity.owner != 0;
        if (old && !owner_changed && changed.empty() && dropped.empty())
            return false;

        record.clear();
        ByteWriter out(record);
        out.u32(entity.id);
        out.u8(static_cast<std::uint8_t>((owner_changed ? kOwnerFollows : 0) | (dropped.empty() ? 0 : kDropsFollow)));
        if (owner_changed)
            out.u16(entity.owner);
        out.u8(static_cast<std::uint8_t>(changed.size()));
        for (auto const* component : changed) {
            out.u16(component->type);
            if (component->length < kLongLength) {
                out.u8(static_cast<std::uint8_t>(component->length));
            } else {
                out.u8(kLongLength);
                out.u16(static_cast<std::uint16_t>(component->length));
            }
            out.bytes(state.bytes(*component));
        }
        if (!dropped.empty()) {
            out.u8(static_cast<std::uint8_t>(dropped.size()));
            for (std::uint16_t type : dropped)
                out.u16(type);
        }
        return true;
    };

    // Both lists are sorted by id: walk them side by side.
    std::size_t const now_count = state.entities.size();
    std::size_t const before_count = baseline ? baseline->entities.size() : 0;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < now_count || j < before_count) {
        if (j == before_count || (i < now_count && state.entities[i].id < baseline->entities[j].id)) {
            if (write_entity(state.entities[i], nullptr) && !push())
                return {};
            ++i;
        } else if (i == now_count || baseline->entities[j].id < state.entities[i].id) {
            record.clear();
            ByteWriter out(record);
            out.u32(baseline->entities[j].id);
            out.u8(kGone);
            if (!push())
                return {};
            ++j;
        } else {
            if (write_entity(state.entities[i], &baseline->entities[j]) && !push())
                return {};
            ++i;
            ++j;
        }
    }

    for (std::size_t m = 0; m < messages.size(); ++m) {
        Bytes& message = messages[m];
        message[kPartAt] = static_cast<std::uint8_t>(m);
        message[kPartAt + 1] = static_cast<std::uint8_t>(messages.size());
        message[kRecordCountAt] = static_cast<std::uint8_t>(counts[m]);
        message[kRecordCountAt + 1] = static_cast<std::uint8_t>(counts[m] >> 8);
    }
    return messages;
}

std::vector<Bytes> const& Replication::snapshot_for(ClientId client)
{
    static std::vector<Bytes> const nothing;
    auto current = _history.find(_captured_tick);
    if (!_has_captured || current == _history.end())
        return nothing;

    std::int64_t baseline = -1;
    if (auto acked = _acked.find(client); acked != _acked.end() && acked->second < _captured_tick
        && _history.contains(acked->second))
        baseline = acked->second;

    auto [it, added] = _encoded.try_emplace(baseline);
    if (added) {
        if (baseline >= 0)
            it->second = encode(current->second, _captured_tick, &_history.at(static_cast<std::uint32_t>(baseline)),
                static_cast<std::uint32_t>(baseline));
        // A delta that wouldn't fit: everything instead (which always does).
        if (it->second.empty())
            it->second = encode(current->second, _captured_tick, nullptr, 0);
    }
    for (auto const& message : it->second)
        _last_snapshot_bytes += message.size();
    return it->second;
}

std::vector<Bytes> Replication::write_snapshot(ecs::registry& reg, std::uint32_t tick)
{
    capture(reg, tick);
    std::vector<Bytes> messages = encode(_history.at(tick), tick, nullptr, 0);
    for (auto const& message : messages)
        _last_snapshot_bytes += message.size();
    return messages;
}

void Replication::acknowledge(ClientId client, std::uint32_t tick)
{
    if (!_history.contains(tick))
        return;
    auto [it, added] = _acked.try_emplace(client, tick);
    if (!added && tick > it->second)
        it->second = tick;
}

void Replication::forget(ClientId client)
{
    _acked.erase(client);
}

// --- Client --- //

void Replication::receive_snapshot(std::span<std::uint8_t const> message, double now)
{
    ByteReader in(message);
    std::uint8_t const kind = in.u8();
    std::uint32_t const tick = in.u32();
    std::uint32_t const baseline = in.u32();
    std::uint8_t const flags = in.u8();
    std::uint8_t const part = in.u8();
    std::uint8_t const count = in.u8();
    if (!in.ok() || kind != kSnapshotMessage || count == 0 || part >= count || (flags & ~kDelta) != 0)
        return;
    if ((flags & kDelta) != 0 && baseline >= tick)
        return;
    if (_has_received && tick <= _received_tick)
        return;

    Partial& partial = _partial[tick];
    if (partial.count == 0) {
        partial.count = count;
        partial.baseline = baseline;
        partial.flags = flags;
        partial.parts.resize(count);
    } else if (partial.count != count || partial.baseline != baseline || partial.flags != flags) {
        return;
    }
    if (!partial.parts[part].empty())
        return;
    partial.parts[part].assign(message.begin(), message.end());

    if (++partial.received == partial.count) {
        Partial const complete = std::move(partial);
        // This tick and older ones: nothing to wait for any more.
        _partial.erase(_partial.begin(), std::next(_partial.find(tick)));
        rebuild(tick, complete, now);
        return;
    }
    while (_partial.size() > kMaxPartialTicks)
        _partial.erase(_partial.begin());
}

void Replication::rebuild(std::uint32_t tick, Partial const& partial, double now)
{
    State const* base = nullptr;
    if ((partial.flags & kDelta) != 0) {
        auto it = _received.find(partial.baseline);
        if (it == _received.end())
            return; // a tick we no longer have (or never had)
        base = &it->second.state;
    }

    // Read every part before building anything: a malformed snapshot is
    // dropped whole.
    struct Piece {
        std::uint16_t type;
        std::span<std::uint8_t const> bytes;
    };
    struct Record {
        std::uint32_t id = 0;
        std::uint8_t flags = 0;
        ClientId owner = 0;
        std::size_t first = 0; // in pieces
        std::size_t count = 0;
        std::size_t first_drop = 0; // in drops
        std::size_t drop_count = 0;
    };
    std::vector<Record> records;
    std::vector<Piece> pieces;
    std::vector<std::uint16_t> drops;
    std::size_t bytes = 0;
    for (auto const& part : partial.parts) {
        bytes += part.size();
        ByteReader in(part);
        in.bytes(kRecordCountAt);
        std::uint16_t const count = in.u16();
        for (std::uint16_t r = 0; r < count && in.ok(); ++r) {
            Record record;
            record.id = in.u32();
            record.flags = in.u8();
            if ((record.flags & ~kRecordFlags) != 0 || ((record.flags & kGone) != 0 && record.flags != kGone))
                return;
            if (record.flags != kGone) {
                if ((record.flags & kOwnerFollows) != 0)
                    record.owner = in.u16();
                record.first = pieces.size();
                record.count = in.u8();
                for (std::size_t c = 0; c < record.count && in.ok(); ++c) {
                    std::uint16_t const type = in.u16();
                    std::size_t length = in.u8();
                    if (length == kLongLength)
                        length = in.u16();
                    pieces.push_back({ type, in.bytes(length) });
                }
                if ((record.flags & kDropsFollow) != 0) {
                    record.first_drop = drops.size();
                    record.drop_count = in.u8();
                    for (std::size_t d = 0; d < record.drop_count && in.ok(); ++d)
                        drops.push_back(in.u16());
                }
            }
            records.push_back(record);
        }
        if (!in.ok() || in.remaining() != 0)
            return;
    }
    std::sort(records.begin(), records.end(), [](Record const& a, Record const& b) { return a.id < b.id; });
    for (std::size_t r = 0; r < records.size(); ++r)
        if (records[r].id == 0 || (r > 0 && records[r].id == records[r - 1].id))
            return;

    // The baseline, with the records over it (both sorted by id).
    State state;
    auto copy = [&](State::Entity const& entity) {
        state.entities.push_back({ entity.id, entity.owner, static_cast<std::uint32_t>(state.components.size()), 0 });
        for (auto const& component : base->components_of(entity))
            state.add_component(component.type, base->bytes(component));
    };
    std::size_t const before_count = base ? base->entities.size() : 0;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < before_count || j < records.size()) {
        if (j == records.size() || (i < before_count && base->entities[i].id < records[j].id)) {
            copy(base->entities[i++]);
            continue;
        }
        Record const& record = records[j++];
        State::Entity const* old = nullptr;
        if (i < before_count && base->entities[i].id == record.id)
            old = &base->entities[i++];
        if (record.flags == kGone)
            continue;

        ClientId const owner = (record.flags & kOwnerFollows) != 0 ? record.owner : old ? old->owner : 0;
        state.entities.push_back({ record.id, owner, static_cast<std::uint32_t>(state.components.size()), 0 });
        auto const new_pieces = std::span<Piece const>(pieces).subspan(record.first, record.count);
        auto const lost = std::span<std::uint16_t const>(drops).subspan(record.first_drop, record.drop_count);
        if (old)
            for (auto const& component : base->components_of(*old)) {
                bool const replaced = std::ranges::any_of(new_pieces, [&](Piece const& p) { return p.type == component.type; });
                bool const dropped = std::ranges::find(lost, component.type) != lost.end();
                if (!replaced && !dropped)
                    state.add_component(component.type, base->bytes(component));
            }
        for (auto const& piece : new_pieces)
            state.add_component(piece.type, piece.bytes);
    }

    _received.insert_or_assign(tick, Received { std::move(state), now });
    _has_received = true;
    _received_tick = tick;
    _last_snapshot_bytes = bytes;
    while (_received.begin()->first + kHistoryTicks < tick)
        _received.erase(_received.begin());
}

bool Replication::apply(ecs::registry& reg, ClientId me)
{
    if (_received.empty())
        return false;
    auto const& [tick, newest] = *_received.rbegin();
    if (_has_applied && tick <= _applied_tick)
        return false;
    apply_state(reg, me, newest.state, tick);
    return true;
}

double Replication::presented_tick() const
{
    if (!_has_applied)
        return 0.0;
    double const applied = _applied_tick;
    return _playing ? std::clamp(_play_tick, applied, std::max(applied, double(_received_tick))) : applied;
}

bool Replication::present(ecs::registry& reg, ClientId me, double now, double tick_seconds, double delay)
{
    if (_received.empty() || !(tick_seconds > 0.0))
        return false;

    // A tick's offset is when it arrived, minus its own time. The smallest
    // is the quickest one came: at that pace the newest tick, now, is
    // (now - base) / tick. Playing `delay` behind that, the next tick is
    // always there already, if the delay covers the gap between two
    // snapshots and how late one can be.
    double base = std::numeric_limits<double>::infinity();
    for (auto const& [tick, received] : _received)
        base = std::min(base, received.time - tick * tick_seconds);
    if (delay < 0.0) {
        std::vector<double> lateness;
        lateness.reserve(_received.size());
        for (auto const& [tick, received] : _received)
            lateness.push_back(received.time - tick * tick_seconds - base);
        std::sort(lateness.begin(), lateness.end());
        // The worst but one: a single late snapshot doesn't set the pace.
        double const spread = lateness.size() >= 3 ? lateness[lateness.size() - 2] : lateness.back();
        double gap = 1.0;
        if (_received.size() >= 2)
            gap = double(_received.rbegin()->first - _received.begin()->first) / double(_received.size() - 1);
        delay = std::clamp((gap + 0.25) * tick_seconds + spread, tick_seconds, kMaxDelay);
    }
    _delay = delay;

    double const target = (now - base - delay) / tick_seconds;
    if (!_playing || std::abs(target - _play_tick) > kResyncTicks) {
        _play_tick = target;
        _playing = true;
    } else {
        // Plays at the clock's pace, drifting back toward the target: a
        // delay that changes speeds the playback up or slows it down a
        // little, it doesn't jump.
        double const elapsed = std::max(0.0, now - _last_present);
        _play_tick += elapsed / tick_seconds;
        _play_tick += (target - _play_tick) * std::min(1.0, elapsed / kSettleSeconds);
    }
    _last_present = now;

    // The newest tick at or before the playback time (the oldest kept if
    // it's earlier than all), never one older than the tick applied.
    auto current = _received.end();
    for (auto it = _received.begin(); it != _received.end() && double(it->first) <= _play_tick; ++it)
        current = it;
    if (current == _received.end())
        current = _received.begin();
    if (_has_applied && current->first < _applied_tick) {
        current = _received.lower_bound(_applied_tick);
        if (current == _received.end())
            current = std::prev(_received.end());
    }

    bool applied = false;
    if (!_has_applied || current->first > _applied_tick) {
        apply_state(reg, me, current->second.state, current->first);
        applied = true;
    }
    // Waiting for the next tick: stays on this one.
    if (auto next = std::next(current); next != _received.end()) {
        double const t = (_play_tick - double(current->first)) / double(next->first - current->first);
        blend(reg, current->second.state, next->second.state, static_cast<float>(std::clamp(t, 0.0, 1.0)));
    }
    return applied;
}

void Replication::apply_state(ecs::registry& reg, ClientId me, State const& state, std::uint32_t tick)
{
    _has_applied = true;
    _applied_tick = tick;

    for (auto const& entity : state.entities) {
        auto& replicated = reg.get_components<Replicated>();
        std::optional<ecs::entity> local;
        if (auto it = _entities.find(entity.id); it != _entities.end()
            && reg.is_entity_valid(it->second) && replicated.contains(it->second)
            && replicated[it->second]->id == entity.id)
            local = it->second;

        if (!local && me != 0 && entity.owner == me) {
            // Ours: onto the LocalAvatar, unless it already stands for
            // another of our entities in this same tick.
            auto const& avatars = reg.get_components<LocalAvatar>().used_indices();
            if (!avatars.empty()) {
                ecs::entity const avatar = reg.entity_from_index(avatars.front());
                bool const taken = replicated.contains(avatar) && replicated[avatar]->id != entity.id
                    && state.find(replicated[avatar]->id) != nullptr;
                if (!taken)
                    local = avatar;
            }
        }
        if (!local)
            local = reg.create_entity();
        _entities.insert_or_assign(entity.id, *local);

        ecs::entity const e = *local;
        if (reg.get_components<Replicated>().contains(e))
            reg.get_components<Replicated>()[e]->id = entity.id;
        else
            reg.emplace_component<Replicated>(e, Replicated { entity.id });
        if (reg.get_components<Owner>().contains(e))
            reg.get_components<Owner>()[e]->client = entity.owner;
        else
            reg.emplace_component<Owner>(e, Owner { entity.owner });

        auto const components = state.components_of(entity);
        bool const avatar = reg.get_components<LocalAvatar>().contains(e);
        for (auto const& registered : _entries) {
            if (avatar && registered.local)
                continue;
            State::Component const* found = nullptr;
            for (auto const& component : components)
                if (component.type == registered.id)
                    found = &component;
            if (!found) {
                registered.remove(reg, e);
                continue;
            }
            ByteReader in(state.bytes(*found));
            registered.read(reg, e, in);
        }
    }

    // Gone from the server: deleted here too, except the LocalAvatar,
    // which only stops standing for it.
    for (auto it = _entities.begin(); it != _entities.end();) {
        if (state.find(it->first)) {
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
}

void Replication::blend(ecs::registry& reg, State const& from, State const& to, float t)
{
    std::vector<Entry const*> blended;
    for (auto const& e : _entries)
        if (e.blend)
            blended.push_back(&e);
    if (blended.empty())
        return;

    auto bytes_of = [](State const& state, State::Entity const& entity, std::uint16_t type) {
        for (auto const& component : state.components_of(entity))
            if (component.type == type)
                return std::optional(state.bytes(component));
        return std::optional<std::span<std::uint8_t const>> {};
    };
    for (auto const& entity : from.entities) {
        State::Entity const* next = to.find(entity.id);
        auto local = _entities.find(entity.id);
        if (!next || local == _entities.end() || !reg.is_entity_valid(local->second))
            continue;
        bool const avatar = reg.get_components<LocalAvatar>().contains(local->second);
        for (Entry const* e : blended) {
            if (avatar && e->local)
                continue;
            auto const a = bytes_of(from, entity, e->id);
            auto const b = bytes_of(to, *next, e->id);
            if (a && b)
                e->blend(reg, local->second, *a, *b, t);
        }
    }
}

// --- Both --- //

std::optional<ecs::entity> Replication::find(std::uint32_t id) const
{
    auto it = _entities.find(id);
    if (it == _entities.end())
        return std::nullopt;
    return it->second;
}

// --- Wire helpers --- //

void write_transform(ecs::Transform const& transform, ByteWriter& out)
{
    Vec3 const position = transform.get_local_position();
    Quat const rotation = transform.get_local_rotation();
    Vec3 const scale = transform.get_local_scale();

    float const length = std::sqrt(rotation.w * rotation.w + rotation.x * rotation.x
        + rotation.y * rotation.y + rotation.z * rotation.z);
    bool const rotated = finite(length) && length > 0.0f
        && (rotation.x != 0.0f || rotation.y != 0.0f || rotation.z != 0.0f);
    std::uint8_t flags = rotated ? kRotated : 0;
    if (scale.x != scale.y || scale.y != scale.z)
        flags |= kScaled;
    else if (scale.x != 1.0f)
        flags |= kUniformScale;
    if (transform.teleports() != 0)
        flags |= kTeleported;

    out.u8(flags);
    out.f32(position.x);
    out.f32(position.y);
    out.f32(position.z);
    if (rotated) {
        // Smallest three: q and -q are the same rotation, so the largest
        // component is made positive and left out (it's what makes the
        // others a unit quaternion); 2 bits say which one it was.
        float const c[4] = { rotation.w / length, rotation.x / length, rotation.y / length, rotation.z / length };
        int largest = 0;
        for (int i = 1; i < 4; ++i)
            if (std::abs(c[i]) > std::abs(c[largest]))
                largest = i;
        float const sign = c[largest] < 0.0f ? -1.0f : 1.0f;
        std::uint64_t bits = static_cast<std::uint64_t>(largest);
        int shift = 2;
        for (int i = 0; i < 4; ++i) {
            if (i == largest)
                continue;
            float const v = std::clamp(c[i] * sign / kQuatRange, -1.0f, 1.0f);
            bits |= static_cast<std::uint64_t>(std::lround((v * 0.5f + 0.5f) * kQuatSteps)) << shift;
            shift += 15;
        }
        out.u16(static_cast<std::uint16_t>(bits));
        out.u16(static_cast<std::uint16_t>(bits >> 16));
        out.u16(static_cast<std::uint16_t>(bits >> 32));
    }
    if (flags & kScaled) {
        out.f32(scale.x);
        out.f32(scale.y);
        out.f32(scale.z);
    } else if (flags & kUniformScale) {
        out.f32(scale.x);
    }
    if (flags & kTeleported)
        out.u8(transform.teleports());
}

bool read_transform(ByteReader& in, ecs::Transform& transform)
{
    std::uint8_t const flags = in.u8();
    if ((flags & ~(kRotated | kUniformScale | kScaled | kTeleported)) != 0 || ((flags & kUniformScale) && (flags & kScaled)))
        return false;
    float const x = in.f32();
    float const y = in.f32();
    float const z = in.f32();
    Quat rotation { 1.0f, 0.0f, 0.0f, 0.0f };
    if (flags & kRotated) {
        std::uint64_t const low = in.u16();
        std::uint64_t const middle = in.u16();
        std::uint64_t const high = in.u16();
        std::uint64_t const bits = low | (middle << 16) | (high << 32);
        int const largest = static_cast<int>(bits & 3);
        float c[4] = {};
        float sum = 0.0f;
        int shift = 2;
        for (int i = 0; i < 4; ++i) {
            if (i == largest)
                continue;
            float const q = static_cast<float>((bits >> shift) & 0x7FFF);
            shift += 15;
            c[i] = (q / kQuatSteps * 2.0f - 1.0f) * kQuatRange;
            sum += c[i] * c[i];
        }
        c[largest] = std::sqrt(std::max(0.0f, 1.0f - sum));
        rotation = glm::normalize(Quat { c[0], c[1], c[2], c[3] });
    }
    Vec3 scale { 1.0f, 1.0f, 1.0f };
    if (flags & kScaled) {
        scale.x = in.f32();
        scale.y = in.f32();
        scale.z = in.f32();
    } else if (flags & kUniformScale) {
        float const s = in.f32();
        scale = { s, s, s };
    }
    std::uint8_t const teleports = flags & kTeleported ? in.u8() : 0;
    if (!in.ok() || in.remaining() != 0)
        return false;
    for (float value : { x, y, z, scale.x, scale.y, scale.z })
        if (!finite(value))
            return false;
    transform.set_local_position({ x, y, z });
    transform.set_local_rotation(rotation);
    transform.set_local_scale(scale);
    transform.set_teleports(teleports);
    return true;
}

void blend_transform(ecs::Transform const& from, ecs::Transform const& to, float t, ecs::Transform& out)
{
    // Where it was until it is elsewhere: nothing in between.
    if (from.teleports() != to.teleports())
        t = 0.0f;
    out.set_local_position(glm::mix(from.get_local_position(), to.get_local_position(), t));
    out.set_local_rotation(glm::slerp(from.get_local_rotation(), to.get_local_rotation(), t));
    out.set_local_scale(glm::mix(from.get_local_scale(), to.get_local_scale(), t));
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

Bytes write_inputs(std::deque<input::PlayerInput> const& inputs)
{
    Bytes message;
    ByteWriter out(message);
    out.u8(kInputsMessage);
    out.u8(static_cast<std::uint8_t>(inputs.size()));
    out.u32(inputs.empty() ? 0 : static_cast<std::uint32_t>(inputs.front().tick));
    for (input::PlayerInput const& input : inputs) {
        out.u32(input.buttons);
        for (float axis : input.axes)
            out.f32(axis);
    }
    return message;
}

bool read_inputs(std::span<std::uint8_t const> message, std::vector<input::PlayerInput>& inputs)
{
    ByteReader in(message);
    if (in.u8() != kInputsMessage)
        return false;
    std::size_t const count = in.u8();
    std::uint32_t const first = in.u32();
    if (count == 0 || count > InputBuffer::kRepeated)
        return false;
    std::vector<input::PlayerInput> read(count);
    for (std::size_t i = 0; i < count; ++i) {
        read[i].tick = first + static_cast<std::uint32_t>(i);
        read[i].buttons = in.u32();
        for (float& axis : read[i].axes) {
            axis = in.f32();
            if (!finite(axis))
                return false;
        }
    }
    if (!in.ok() || in.remaining() != 0)
        return false;
    inputs = std::move(read);
    return true;
}

void InputBuffer::sample(input::PlayerInput const& input)
{
    // A gap (a tick not sampled): what came before can't go with it.
    if (!inputs.empty() && inputs.back().tick + 1 != input.tick)
        inputs.clear();
    inputs.push_back(input);
    if (inputs.size() > kRepeated)
        inputs.pop_front();
}

void InputBuffer::receive(std::vector<input::PlayerInput> const& received)
{
    for (input::PlayerInput const& input : received) {
        auto const tick = static_cast<std::uint32_t>(input.tick);
        if (tick <= newest)
            continue;
        newest = tick;
        inputs.push_back(input);
    }
    // Silent, then everything at once: only the last ones matter.
    while (inputs.size() > kMost * 2)
        inputs.pop_front();
}

std::optional<input::PlayerInput> InputBuffer::next()
{
    if (inputs.empty())
        flowing = false;
    else if (inputs.size() >= kCushion)
        flowing = true;
    if (!flowing)
        return std::nullopt;
    input::PlayerInput taken = inputs.front();
    inputs.pop_front();
    if (inputs.size() >= kMost) {
        // Late: two at once, no press lost.
        std::uint32_t const pressed = taken.buttons;
        taken = inputs.front();
        taken.buttons |= pressed;
        inputs.pop_front();
    }
    return taken;
}

Bytes write_snapshot_ack(std::uint32_t tick)
{
    Bytes message;
    ByteWriter out(message);
    out.u8(kSnapshotAckMessage);
    out.u32(tick);
    return message;
}

bool read_snapshot_ack(std::span<std::uint8_t const> message, std::uint32_t& tick)
{
    ByteReader in(message);
    if (in.u8() != kSnapshotAckMessage)
        return false;
    std::uint32_t const acked = in.u32();
    if (!in.ok() || in.remaining() != 0)
        return false;
    tick = acked;
    return true;
}

}

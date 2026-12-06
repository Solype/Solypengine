#include "net/Connection.hpp"
#include <algorithm>

namespace net {

namespace {

// Weight of a new sample in the smoothed RTT and loss.
constexpr double kRttSmoothing = 0.125;
constexpr float kLossSmoothing = 0.05f;
// Resend a reliable message after max(this, 1.5 RTT) without its ack.
constexpr double kMinResendDelay = 0.1;

struct ParsedMessage {
    Channel channel;
    std::uint16_t id;
    std::span<std::uint8_t const> data;
};

}

Connection::Connection(double now, ConnectionConfig const& config)
    : _config(config)
    , _last_receive(now)
{
}

bool Connection::send(Channel channel, std::span<std::uint8_t const> data)
{
    if (data.size() > kMaxMessageSize)
        return false;
    if (channel == Channel::Unreliable) {
        _unreliable_queue.emplace_back(data.begin(), data.end());
        return true;
    }
    if (_reliable_queue.size() >= kReliableWindow)
        return false;
    _reliable_queue.push_back({ _next_reliable_id++, Bytes(data.begin(), data.end()), -1.0 });
    return true;
}

double Connection::resend_delay() const
{
    return std::max(kMinResendDelay, _srtt * 1.5);
}

std::vector<Bytes> Connection::write_packets(double now)
{
    resolve_losses(now);

    std::vector<OutgoingReliable*> due;
    double const delay = resend_delay();
    for (auto& message : _reliable_queue)
        if (message.last_sent < 0.0 || now - message.last_sent >= delay)
            due.push_back(&message);

    bool const heartbeat = now - _last_send >= _config.heartbeat_interval;
    if (due.empty() && _unreliable_queue.empty() && !heartbeat)
        return {};

    std::vector<Bytes> packets;
    std::size_t next_reliable = 0;
    std::size_t next_unreliable = 0;
    do {
        Bytes packet;
        packet.reserve(kMaxPacketSize);
        ByteWriter out(packet);

        PacketHeader header;
        header.version = _config.protocol_version;
        header.type = PacketType::Payload;
        header.sequence = _next_sequence++;
        if (_has_remote) {
            header.flags = PacketHeader::kHasAck;
            header.ack = _remote_sequence;
            header.ack_bits = _remote_bits;
            double const held = std::clamp((now - _remote_receive_time) * 10000.0, 0.0, 65535.0);
            header.ack_delay = static_cast<std::uint16_t>(held);
        }
        write_header(out, header);

        SentPacket& slot = _sent[header.sequence % kSentHistory];
        if (slot.used && !slot.resolved)
            add_loss_sample(slot.acked ? 0.0f : 1.0f);
        slot = SentPacket { header.sequence, true, false, false, now, {} };

        // Reliable messages first: they are what an ack must not miss.
        while (next_reliable < due.size()) {
            OutgoingReliable& message = *due[next_reliable];
            if (out.size() + 5 + message.data.size() > kMaxPacketSize)
                break;
            out.u8(static_cast<std::uint8_t>(Channel::Reliable));
            out.u16(message.id);
            out.u16(static_cast<std::uint16_t>(message.data.size()));
            out.bytes(message.data);
            message.last_sent = now;
            slot.reliable_ids.push_back(message.id);
            ++next_reliable;
        }
        while (next_unreliable < _unreliable_queue.size()) {
            Bytes const& message = _unreliable_queue[next_unreliable];
            if (out.size() + 3 + message.size() > kMaxPacketSize)
                break;
            out.u8(static_cast<std::uint8_t>(Channel::Unreliable));
            out.u16(static_cast<std::uint16_t>(message.size()));
            out.bytes(message);
            ++next_unreliable;
        }

        ++_stats.packets_sent;
        _stats.bytes_sent += packet.size();
        packets.push_back(std::move(packet));
        // Every message fits alone in a fresh packet (kMaxMessageSize), so
        // each pass writes at least one and this ends.
    } while (next_reliable < due.size() || next_unreliable < _unreliable_queue.size());

    _unreliable_queue.clear();
    _last_send = now;
    return packets;
}

bool Connection::read_packet(PacketHeader const& header, ByteReader& in, double now, std::vector<ReceivedMessage>& out)
{
    std::size_t const size = kHeaderSize + in.remaining();

    // Parse everything before touching any state: a malformed packet must
    // not be acked, or the reliable messages in it would count as delivered.
    std::vector<ParsedMessage> messages;
    while (in.remaining() > 0) {
        std::uint8_t const channel = in.u8();
        std::uint16_t id = 0;
        if (channel == static_cast<std::uint8_t>(Channel::Reliable))
            id = in.u16();
        else if (channel != static_cast<std::uint8_t>(Channel::Unreliable))
            return false;
        std::uint16_t const length = in.u16();
        auto data = in.bytes(length);
        if (!in.ok())
            return false;
        messages.push_back({ static_cast<Channel>(channel), id, data });
    }

    if (!record_received(header.sequence, now))
        return false;

    _last_receive = now;
    ++_stats.packets_received;
    _stats.bytes_received += size;
    if (header.flags & PacketHeader::kHasAck)
        apply_acks(header, now);

    for (auto const& message : messages) {
        if (message.channel == Channel::Unreliable) {
            out.push_back({ Channel::Unreliable, Bytes(message.data.begin(), message.data.end()) });
            continue;
        }
        // Behind _next_expected_id (delivered already) or past the window
        // (can't happen with a sender keeping to kReliableWindow): ignored.
        std::uint16_t const offset = static_cast<std::uint16_t>(message.id - _next_expected_id);
        if (offset >= kReliableWindow)
            continue;
        IncomingReliable& slot = _incoming[message.id % kReliableWindow];
        if (slot.filled)
            continue;
        slot = IncomingReliable { true, message.id, Bytes(message.data.begin(), message.data.end()) };
    }
    for (;;) {
        IncomingReliable& slot = _incoming[_next_expected_id % kReliableWindow];
        if (!slot.filled || slot.id != _next_expected_id)
            break;
        out.push_back({ Channel::Reliable, std::move(slot.data) });
        slot = IncomingReliable {};
        ++_next_expected_id;
    }
    return true;
}

bool Connection::record_received(std::uint16_t sequence, double now)
{
    if (!_has_remote) {
        _has_remote = true;
        _remote_sequence = sequence;
        _remote_bits = 0;
        _remote_receive_time = now;
        return true;
    }
    if (sequence == _remote_sequence)
        return false;
    if (sequence_greater(sequence, _remote_sequence)) {
        std::uint16_t const shift = static_cast<std::uint16_t>(sequence - _remote_sequence);
        if (shift < 32)
            _remote_bits = (_remote_bits << shift) | (1u << (shift - 1));
        else if (shift == 32)
            _remote_bits = 1u << 31;
        else
            _remote_bits = 0;
        _remote_sequence = sequence;
        _remote_receive_time = now;
        return true;
    }
    std::uint16_t const back = static_cast<std::uint16_t>(_remote_sequence - sequence);
    if (back > 32)
        return false; // too old to tell whether it's a duplicate
    std::uint32_t const mask = 1u << (back - 1);
    if (_remote_bits & mask)
        return false;
    _remote_bits |= mask;
    return true;
}

void Connection::apply_acks(PacketHeader const& header, double now)
{
    // RTT from the newest ack only: the other end says how long it held it
    // before answering, which a heartbeat-paced reply would otherwise add.
    SentPacket const& newest = _sent[header.ack % kSentHistory];
    if (newest.used && newest.sequence == header.ack && !newest.acked) {
        double const sample = std::max(0.0, now - newest.time - header.ack_delay / 10000.0);
        _srtt = _srtt == 0.0 ? sample : _srtt + kRttSmoothing * (sample - _srtt);
        _stats.rtt_ms = static_cast<float>(_srtt * 1000.0);
    }
    ack_packet(header.ack);
    for (int i = 0; i < 32; ++i)
        if (header.ack_bits & (1u << i))
            ack_packet(static_cast<std::uint16_t>(header.ack - 1 - i));
}

void Connection::ack_packet(std::uint16_t sequence)
{
    SentPacket& slot = _sent[sequence % kSentHistory];
    if (!slot.used || slot.sequence != sequence || slot.acked)
        return;
    slot.acked = true;
    if (!slot.resolved) {
        slot.resolved = true;
        add_loss_sample(0.0f);
    }
    for (std::uint16_t id : slot.reliable_ids) {
        auto it = std::find_if(_reliable_queue.begin(), _reliable_queue.end(),
            [id](OutgoingReliable const& message) { return message.id == id; });
        if (it != _reliable_queue.end())
            _reliable_queue.erase(it);
    }
    slot.reliable_ids.clear();
}

void Connection::resolve_losses(double now)
{
    for (auto& slot : _sent) {
        if (slot.used && !slot.resolved && !slot.acked && now - slot.time > kLossAfter) {
            slot.resolved = true;
            add_loss_sample(1.0f);
        }
    }
}

void Connection::add_loss_sample(float lost)
{
    _stats.loss += kLossSmoothing * (lost - _stats.loss);
}

void Connection::note_sent(std::size_t bytes, double now)
{
    ++_stats.packets_sent;
    _stats.bytes_sent += bytes;
    _last_send = now;
}

void Connection::note_received(std::size_t bytes, double now)
{
    ++_stats.packets_received;
    _stats.bytes_received += bytes;
    _last_receive = now;
}

}

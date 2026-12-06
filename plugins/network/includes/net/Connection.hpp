#pragma once

#include "net/Protocol.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <span>
#include <vector>

namespace net {

// Timings shared by both ends of a connection.
struct ConnectionConfig {
    // Protocol version this end speaks (kProtocolVersion; tests change it).
    std::uint16_t protocol_version = kProtocolVersion;
    // A connected end sends at least one packet this often, even with
    // nothing to say: it keeps acks (and so RTT, loss and reliable resends)
    // flowing, and tells the other end it's still there.
    double heartbeat_interval = 0.1;
    // Nothing received for this long: the other end is gone.
    double timeout = 5.0;
};

// What a connection measured so far.
struct ConnectionStats {
    // Smoothed round-trip time, from the acks (0 until the first one).
    float rtt_ms = 0.0f;
    // Share of packets never acknowledged within a second, smoothed, in
    // [0, 1].
    float loss = 0.0f;
    std::uint64_t packets_sent = 0;
    std::uint64_t packets_received = 0;
    std::uint64_t bytes_sent = 0;
    std::uint64_t bytes_received = 0;
};

struct ReceivedMessage {
    Channel channel = Channel::Unreliable;
    Bytes data;
};

// One end of an established connection: sequence numbers and acks,
// RTT and loss, and the two channels. It only turns messages into
// Payload packets and back; the Server or Client owns it and does the
// sending, the handshake and the timeouts.
//
// A Payload packet is the header, then messages until the end:
//   u8 channel  [u16 message id, Reliable only]  u16 length  bytes
class Connection {
public:
    explicit Connection(double now, ConnectionConfig const& config = {});

    // Largest message that fits in one packet with its header.
    static constexpr std::size_t kMaxMessageSize = kMaxPacketSize - kHeaderSize - 5;
    // Reliable messages sent but not acknowledged yet: send() refuses more.
    // Also the receiver's reorder window, so nothing acked is ever dropped.
    static constexpr std::size_t kReliableWindow = 256;

    // Queues a message for the next write_packets. false if it's larger
    // than kMaxMessageSize, or (Reliable) kReliableWindow messages are
    // still waiting for their ack.
    bool send(Channel channel, std::span<std::uint8_t const> data);

    // The packets to send now: every queued unreliable message, the
    // reliable ones never sent or due for a resend, split over as many
    // packets as needed (each <= kMaxPacketSize). A packet with no message
    // at all only when a heartbeat is due. Empty if there's nothing to send.
    std::vector<Bytes> write_packets(double now);

    // Reads a Payload packet whose header `in` has just read. Duplicated
    // and too old packets (behind the 33 tracked) are dropped: false.
    // Otherwise the acks it carries are applied, and its messages that are
    // ready (in order, for Reliable) are appended to `out`. false, with
    // nothing appended, if it's malformed.
    bool read_packet(PacketHeader const& header, ByteReader& in, double now, std::vector<ReceivedMessage>& out);

    // Last time a packet was received from / sent to the other end.
    double last_receive_time() const { return _last_receive; }
    double last_send_time() const { return _last_send; }
    // Counts a sent or received packet that didn't go through this class
    // (a handshake packet), for the stats and the timeout.
    void note_sent(std::size_t bytes, double now);
    void note_received(std::size_t bytes, double now);

    ConnectionStats const& stats() const { return _stats; }
    ConnectionConfig const& config() const { return _config; }

private:
    struct SentPacket {
        std::uint16_t sequence = 0;
        bool used = false;
        bool acked = false;
        bool resolved = false; // counted in the loss average already
        double time = 0.0;
        std::vector<std::uint16_t> reliable_ids;
    };

    struct OutgoingReliable {
        std::uint16_t id = 0;
        Bytes data;
        double last_sent = -1.0; // < 0: never sent
    };

    struct IncomingReliable {
        bool filled = false;
        std::uint16_t id = 0;
        Bytes data;
    };

    static constexpr std::size_t kSentHistory = 1024;
    static constexpr double kLossAfter = 1.0;

    bool record_received(std::uint16_t sequence, double now);
    void apply_acks(PacketHeader const& header, double now);
    void ack_packet(std::uint16_t sequence);
    void resolve_losses(double now);
    void add_loss_sample(float lost);
    double resend_delay() const;

    ConnectionConfig _config;

    // Sending.
    std::uint16_t _next_sequence = 0;
    std::array<SentPacket, kSentHistory> _sent {};
    std::vector<Bytes> _unreliable_queue;
    std::deque<OutgoingReliable> _reliable_queue;
    std::uint16_t _next_reliable_id = 0;

    // Receiving.
    bool _has_remote = false;
    std::uint16_t _remote_sequence = 0;
    std::uint32_t _remote_bits = 0;
    double _remote_receive_time = 0.0; // when _remote_sequence arrived
    std::uint16_t _next_expected_id = 0;
    std::array<IncomingReliable, kReliableWindow> _incoming {};

    double _last_receive = 0.0;
    double _last_send = -1e9;
    double _srtt = 0.0; // seconds, 0 = no sample yet
    ConnectionStats _stats;
};

}

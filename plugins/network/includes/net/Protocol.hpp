#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

// Wire format of the network layer: byte-level reading and writing, the
// packet header, and the constants both ends must agree on. Nothing here
// knows about sockets or the ECS.
//
// Every packet starts with a 18-byte header (little-endian):
//
//   u32 protocol id ("SOLY")  u16 protocol version  u8 type  u8 flags
//   u16 sequence              u16 ack                u32 ack bits
//   u16 ack delay (100 µs units)
//
// `ack` is the newest sequence received from the other end, and bit i of
// `ack bits` says whether `ack - 1 - i` was received too (Glenn Fiedler's
// scheme): every packet acknowledges the 33 before it, so a lost ack is
// covered by the next one. `ack delay` is how long the sender held
// `ack` before this packet went out, taken off the RTT sample. Only Payload packets are sequenced; the
// handshake packets carry 0 there.
namespace net {

inline constexpr std::uint32_t kProtocolId = 0x594C4F53; // "SOLY" on the wire
inline constexpr std::uint16_t kProtocolVersion = 2;
inline constexpr std::uint16_t kDefaultPort = 27015;

// Largest datagram either end sends: under the usual 1500-byte MTU once
// IP and UDP headers are added, so packets are never fragmented.
inline constexpr std::size_t kMaxPacketSize = 1200;
inline constexpr std::size_t kHeaderSize = 18;

using Bytes = std::vector<std::uint8_t>;
using ClientId = std::uint16_t; // 0 = nobody (or the server itself)

enum class PacketType : std::uint8_t {
    ConnectRequest = 1, // client -> server, repeated until answered
    ConnectAccept = 2,  // server -> client: u16 client id
    ConnectReject = 3,  // server -> client: u8 DisconnectReason
    Payload = 4,        // sequenced: acks, then messages (maybe none: a heartbeat)
    Disconnect = 5,     // either way, sent a few times: "I'm leaving"
};

enum class Channel : std::uint8_t {
    // Inputs, snapshots: may be lost, duplicates are dropped, may arrive
    // out of order relative to each other. The next one replaces it.
    Unreliable = 0,
    // Connection-level and game events: resent until acknowledged,
    // delivered exactly once, in the order they were sent.
    Reliable = 1,
};

enum class DisconnectReason : std::uint8_t {
    None = 0,
    Timeout = 1,         // nothing heard for ConnectionConfig::timeout
    Remote = 2,          // the other end sent Disconnect
    Local = 3,           // this end called disconnect()
    VersionMismatch = 4, // rejected: other protocol version
    ServerFull = 5,      // rejected: max_clients reached
};

char const* to_string(DisconnectReason reason);

// Sequence numbers wrap around at 65536: `a` is newer than `b` if it is
// less than half the range ahead of it.
constexpr bool sequence_greater(std::uint16_t a, std::uint16_t b)
{
    return ((a > b) && (a - b <= 32768)) || ((a < b) && (b - a > 32768));
}

// Appends little-endian values to a byte vector.
class ByteWriter {
public:
    explicit ByteWriter(Bytes& out) : _out(out) {}

    void u8(std::uint8_t value);
    void u16(std::uint16_t value);
    void u32(std::uint32_t value);
    void f32(float value); // IEEE 754 bits, as u32
    void bytes(std::span<std::uint8_t const> data);

    std::size_t size() const { return _out.size(); }

private:
    Bytes& _out;
};

// Reads little-endian values from untrusted bytes. Every read is bounds
// checked: past the end, it returns 0 (or nothing) and the reader turns
// !ok() for good, so a parser can read a whole structure and check ok()
// once at the end.
class ByteReader {
public:
    explicit ByteReader(std::span<std::uint8_t const> data) : _data(data) {}

    std::uint8_t u8();
    std::uint16_t u16();
    std::uint32_t u32();
    float f32();
    // `count` bytes as a sub-span of the input, empty (and !ok()) if fewer
    // remain.
    std::span<std::uint8_t const> bytes(std::size_t count);

    bool ok() const { return _ok; }
    std::size_t remaining() const { return _ok ? _data.size() - _pos : 0; }

private:
    bool take(std::size_t count);

    std::span<std::uint8_t const> _data;
    std::size_t _pos = 0;
    bool _ok = true;
};

struct PacketHeader {
    std::uint16_t version = kProtocolVersion;
    PacketType type = PacketType::Payload;
    // kHasAck: `ack`/`ack_bits` are meaningful (the sender has received
    // something from us yet).
    std::uint8_t flags = 0;
    std::uint16_t sequence = 0;
    std::uint16_t ack = 0;
    std::uint32_t ack_bits = 0;
    // How long the sender had held `ack` when it wrote this, in 100 µs
    // units (saturates at 6.5 s).
    std::uint16_t ack_delay = 0;

    static constexpr std::uint8_t kHasAck = 1;
};

void write_header(ByteWriter& out, PacketHeader const& header);
// false if the data is too short, isn't this protocol (id), or has an
// unknown type. The version is NOT checked: the server answers a wrong one
// with a ConnectReject saying so.
bool read_header(ByteReader& in, PacketHeader& header);

// A header-only packet (ConnectRequest, Disconnect) or one with a small
// body (ConnectAccept: client id, ConnectReject: reason).
Bytes control_packet(PacketType type, std::uint16_t version, std::uint16_t body = 0);

}

#include "net/Protocol.hpp"
#include <bit>

namespace net {

char const* to_string(DisconnectReason reason)
{
    switch (reason) {
    case DisconnectReason::None: return "none";
    case DisconnectReason::Timeout: return "timeout";
    case DisconnectReason::Remote: return "left";
    case DisconnectReason::Local: return "disconnected";
    case DisconnectReason::VersionMismatch: return "protocol version mismatch";
    case DisconnectReason::ServerFull: return "server full";
    }
    return "unknown";
}

void ByteWriter::u8(std::uint8_t value)
{
    _out.push_back(value);
}

void ByteWriter::u16(std::uint16_t value)
{
    _out.push_back(static_cast<std::uint8_t>(value));
    _out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void ByteWriter::u32(std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        _out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void ByteWriter::f32(float value)
{
    u32(std::bit_cast<std::uint32_t>(value));
}

void ByteWriter::bytes(std::span<std::uint8_t const> data)
{
    _out.insert(_out.end(), data.begin(), data.end());
}

bool ByteReader::take(std::size_t count)
{
    if (!_ok || count > _data.size() - _pos) {
        _ok = false;
        return false;
    }
    return true;
}

std::uint8_t ByteReader::u8()
{
    if (!take(1))
        return 0;
    return _data[_pos++];
}

std::uint16_t ByteReader::u16()
{
    if (!take(2))
        return 0;
    std::uint16_t value = static_cast<std::uint16_t>(_data[_pos] | (_data[_pos + 1] << 8));
    _pos += 2;
    return value;
}

std::uint32_t ByteReader::u32()
{
    if (!take(4))
        return 0;
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(_data[_pos + i]) << (8 * i);
    _pos += 4;
    return value;
}

float ByteReader::f32()
{
    return std::bit_cast<float>(u32());
}

std::span<std::uint8_t const> ByteReader::bytes(std::size_t count)
{
    if (!take(count))
        return {};
    auto out = _data.subspan(_pos, count);
    _pos += count;
    return out;
}

void write_header(ByteWriter& out, PacketHeader const& header)
{
    out.u32(kProtocolId);
    out.u16(header.version);
    out.u8(static_cast<std::uint8_t>(header.type));
    out.u8(header.flags);
    out.u16(header.sequence);
    out.u16(header.ack);
    out.u32(header.ack_bits);
    out.u16(header.ack_delay);
}

bool read_header(ByteReader& in, PacketHeader& header)
{
    std::uint32_t const id = in.u32();
    header.version = in.u16();
    std::uint8_t const type = in.u8();
    header.flags = in.u8();
    header.sequence = in.u16();
    header.ack = in.u16();
    header.ack_bits = in.u32();
    header.ack_delay = in.u16();
    if (!in.ok() || id != kProtocolId)
        return false;
    if (type < static_cast<std::uint8_t>(PacketType::ConnectRequest)
        || type > static_cast<std::uint8_t>(PacketType::Disconnect))
        return false;
    header.type = static_cast<PacketType>(type);
    return true;
}

Bytes control_packet(PacketType type, std::uint16_t version, std::uint16_t body)
{
    Bytes packet;
    ByteWriter out(packet);
    PacketHeader header;
    header.version = version;
    header.type = type;
    write_header(out, header);
    if (type == PacketType::ConnectAccept)
        out.u16(body);
    else if (type == PacketType::ConnectReject)
        out.u8(static_cast<std::uint8_t>(body));
    return packet;
}

}

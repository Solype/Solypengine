// Headless tests of the network layer: byte reading and the packet header,
// acks, both channels, sessions (handshake, refusals, heartbeats, timeouts,
// disconnection), RTT and loss measurement, launch options, and parsing
// garbage. Everything runs over the in-memory transport on a fake clock,
// behind the bad-network simulator where it matters, so results are the
// same on every run; one last test goes through real UDP sockets on
// loopback, and replication between two registries. No window.
// Run with `./build.sh test`, `ctest --test-dir build` or
// ./build/plugins/network/network_tests.
#include "components/Transform.hpp"
#include "ecs/Registry.hpp"
#include "net/Connection.hpp"
#include "net/Network.hpp"
#include "net/Protocol.hpp"
#include "net/Replication.hpp"
#include "net/Session.hpp"
#include "net/Transport.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(condition, ...)                                                   \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(condition)) {                                                     \
            ++g_failures;                                                       \
            std::printf("  FAILED %s:%d: %s\n    ", __FILE__, __LINE__, #condition); \
            std::printf(__VA_ARGS__);                                           \
            std::printf("\n");                                                  \
        }                                                                       \
    } while (0)

using net::Bytes;
using net::Channel;
using net::PeerEvent;

Bytes u32_bytes(std::uint32_t value)
{
    Bytes out;
    net::ByteWriter(out).u32(value);
    return out;
}

std::uint32_t read_u32(Bytes const& data)
{
    net::ByteReader in(data);
    return in.u32();
}

// A server and its clients on one in-memory network and one fake clock.
struct World {
    std::shared_ptr<net::MemoryNetwork> network = std::make_shared<net::MemoryNetwork>();
    double now = 0.0;
    std::unique_ptr<net::Server> server;
    std::vector<std::unique_ptr<net::Client>> clients;

    explicit World(net::ServerConfig const& config = {})
    {
        server = std::make_unique<net::Server>(std::make_unique<net::MemoryTransport>(network, "server"), config);
    }

    // A client at `address`, its link to everything (both ways) going
    // through `conditions`. Starts connecting.
    net::Client& add_client(std::string const& address, net::LinkConditions conditions = {},
        net::ConnectionConfig const& config = {}, std::uint32_t seed = 7)
    {
        std::unique_ptr<net::ITransport> transport = std::make_unique<net::MemoryTransport>(network, address);
        if (conditions.active())
            transport = std::make_unique<net::LinkSimulator>(std::move(transport), conditions,
                [this] { return now; }, seed);
        clients.push_back(std::make_unique<net::Client>(std::move(transport), "server", config));
        clients.back()->connect(now);
        return *clients.back();
    }

    void step(double dt = 1.0 / 60.0, bool run_server = true, bool run_clients = true)
    {
        now += dt;
        if (run_server)
            server->update(now);
        if (run_clients)
            for (auto& client : clients)
                client->update(now);
        if (run_server)
            server->flush(now);
        if (run_clients)
            for (auto& client : clients)
                client->flush(now);
    }

    // Steps until every client is connected, or `limit` seconds passed.
    bool connect_all(double limit = 5.0)
    {
        double const end = now + limit;
        while (now < end) {
            step();
            if (std::all_of(clients.begin(), clients.end(),
                    [](auto const& c) { return c->state() == net::Client::State::Connected; }))
                return true;
        }
        return false;
    }
};

bool has_event(std::vector<PeerEvent> const& events, PeerEvent::Kind kind, net::DisconnectReason reason)
{
    return std::any_of(events.begin(), events.end(),
        [&](PeerEvent const& e) { return e.kind == kind && e.reason == reason; });
}

// --- Wire format --- //

void test_bytes()
{
    Bytes data;
    net::ByteWriter out(data);
    out.u8(0xAB);
    out.u16(0x1234);
    out.u32(0xDEADBEEF);
    Bytes const payload { 1, 2, 3 };
    out.bytes(payload);
    CHECK(data.size() == 10, "wrote %zu bytes", data.size());
    CHECK(data[1] == 0x34 && data[2] == 0x12, "u16 not little-endian");

    net::ByteReader in(data);
    CHECK(in.u8() == 0xAB, "u8");
    CHECK(in.u16() == 0x1234, "u16");
    CHECK(in.u32() == 0xDEADBEEF, "u32");
    auto bytes = in.bytes(3);
    CHECK(bytes.size() == 3 && bytes[2] == 3, "bytes");
    CHECK(in.ok() && in.remaining() == 0, "reader not at the end");

    CHECK(in.u8() == 0 && !in.ok(), "read past the end succeeded");
    CHECK(in.remaining() == 0, "remaining after failure");

    net::ByteReader short_reader(std::span<std::uint8_t const>(data.data(), 3));
    short_reader.u32();
    CHECK(!short_reader.ok(), "u32 from 3 bytes");
    CHECK(short_reader.u8() == 0 && !short_reader.ok(), "reader recovered after a failure");

    net::ByteReader huge(data);
    CHECK(huge.bytes(1000).empty() && !huge.ok(), "oversized bytes() succeeded");
}

void test_header()
{
    net::PacketHeader header;
    header.type = net::PacketType::Payload;
    header.flags = net::PacketHeader::kHasAck;
    header.sequence = 65535;
    header.ack = 42;
    header.ack_bits = 0x80000001u;
    header.ack_delay = 1234;
    Bytes data;
    net::ByteWriter out(data);
    net::write_header(out, header);
    CHECK(data.size() == net::kHeaderSize, "header is %zu bytes", data.size());
    CHECK(data[0] == 'S' && data[1] == 'O' && data[2] == 'L' && data[3] == 'Y', "protocol id bytes");

    net::ByteReader in(data);
    net::PacketHeader read;
    CHECK(net::read_header(in, read), "valid header refused");
    CHECK(read.version == net::kProtocolVersion && read.type == net::PacketType::Payload
            && read.flags == net::PacketHeader::kHasAck && read.sequence == 65535 && read.ack == 42
            && read.ack_bits == 0x80000001u && read.ack_delay == 1234,
        "header fields changed on the way");

    for (std::size_t length = 0; length < net::kHeaderSize; ++length) {
        net::ByteReader cut(std::span<std::uint8_t const>(data.data(), length));
        net::PacketHeader ignored;
        CHECK(!net::read_header(cut, ignored), "truncated header (%zu bytes) accepted", length);
    }

    Bytes wrong_id = data;
    wrong_id[0] = 'X';
    net::ByteReader wrong_in(wrong_id);
    CHECK(!net::read_header(wrong_in, read), "other protocol id accepted");

    for (std::uint8_t type : { std::uint8_t(0), std::uint8_t(6), std::uint8_t(255) }) {
        Bytes bad_type = data;
        bad_type[6] = type;
        net::ByteReader bad_in(bad_type);
        CHECK(!net::read_header(bad_in, read), "packet type %u accepted", unsigned(type));
    }

    // Another version still parses: the server has to answer it.
    Bytes other_version = data;
    other_version[4] = 99;
    net::ByteReader other_in(other_version);
    CHECK(net::read_header(other_in, read) && read.version == 99, "other version not readable");
}

void test_sequence_order()
{
    CHECK(net::sequence_greater(1, 0), "1 > 0");
    CHECK(!net::sequence_greater(0, 1), "0 > 1");
    CHECK(net::sequence_greater(0, 65535), "wrap: 0 > 65535");
    CHECK(net::sequence_greater(10, 65000), "wrap: 10 > 65000");
    CHECK(!net::sequence_greater(65535, 0), "wrap: 65535 > 0");
    CHECK(!net::sequence_greater(7, 7), "equal is not greater");
}

// --- Connection --- //

// Feeds packets from one Connection into another.
std::vector<net::ReceivedMessage> deliver(std::vector<Bytes> const& packets, net::Connection& to, double now)
{
    std::vector<net::ReceivedMessage> out;
    for (auto const& packet : packets) {
        net::ByteReader in(packet);
        net::PacketHeader header;
        if (net::read_header(in, header))
            to.read_packet(header, in, now, out);
    }
    return out;
}

void test_packet_splitting()
{
    net::Connection a(0.0);
    net::Connection b(0.0);

    Bytes const too_big(net::Connection::kMaxMessageSize + 1, 7);
    CHECK(!a.send(Channel::Unreliable, too_big), "oversized unreliable message accepted");
    CHECK(!a.send(Channel::Reliable, too_big), "oversized reliable message accepted");
    Bytes const largest(net::Connection::kMaxMessageSize, 9);
    CHECK(a.send(Channel::Reliable, largest), "largest message refused");

    for (std::uint32_t i = 0; i < 10; ++i) {
        Bytes message(500, static_cast<std::uint8_t>(i));
        CHECK(a.send(Channel::Unreliable, message), "message %u refused", i);
    }
    auto packets = a.write_packets(0.0);
    CHECK(packets.size() >= 6, "only %zu packets for ~6 KB", packets.size());
    for (auto const& packet : packets)
        CHECK(packet.size() <= net::kMaxPacketSize, "packet of %zu bytes", packet.size());

    auto received = deliver(packets, b, 0.01);
    CHECK(received.size() == 11, "received %zu of 11 messages", received.size());
    std::size_t unreliable = 0;
    for (auto const& message : received) {
        if (message.channel == Channel::Reliable)
            CHECK(message.data == largest, "largest message changed");
        else
            CHECK(message.data.size() == 500, "unreliable message of %zu bytes", message.data.size());
        unreliable += message.channel == Channel::Unreliable;
    }
    CHECK(unreliable == 10, "%zu unreliable", unreliable);

    // Nothing queued and no heartbeat due: no packet.
    CHECK(a.write_packets(0.01).empty(), "sent with nothing to say");
    CHECK(a.write_packets(0.2).size() == 1, "no heartbeat after 0.2 s");

    // Same packets again: duplicates, dropped.
    CHECK(deliver(packets, b, 0.02).empty(), "duplicate packets delivered");
}

void test_acks()
{
    net::Connection a(0.0);
    net::Connection b(0.0);
    double now = 0.0;

    // a sends 40 packets, b gets every other one, then answers once: its
    // ack covers the last 33 sequences.
    std::vector<Bytes> sent;
    for (int i = 0; i < 40; ++i) {
        now += 0.2; // a heartbeat each time
        auto packets = a.write_packets(now);
        CHECK(packets.size() == 1, "heartbeat %d gave %zu packets", i, packets.size());
        sent.push_back(packets.front());
    }
    for (std::size_t i = 0; i < sent.size(); i += 2)
        deliver({ sent[i] }, b, now);

    Bytes const answer = b.write_packets(now).front();
    net::ByteReader in(answer);
    net::PacketHeader header;
    CHECK(net::read_header(in, header), "b's packet");
    CHECK(header.flags & net::PacketHeader::kHasAck, "no ack flag");
    CHECK(header.ack == 38, "ack %u, newest received is 38", unsigned(header.ack));
    // ack - 1 - i received for odd i (36, 34, ...).
    CHECK(header.ack_bits == 0xAAAAAAAAu, "ack bits %08x", header.ack_bits);

    // A packet older than the 33 tracked can't be told from a duplicate.
    std::vector<net::ReceivedMessage> out;
    net::ByteReader old_in(sent[1]);
    net::PacketHeader old_header;
    net::read_header(old_in, old_header);
    CHECK(!b.read_packet(old_header, old_in, now, out), "packet 1 (37 behind) accepted");
    // One within the window that was missed is still welcome.
    net::ByteReader late_in(sent[37]);
    net::PacketHeader late_header;
    net::read_header(late_in, late_header);
    CHECK(b.read_packet(late_header, late_in, now, out), "late packet 37 refused");

    // A fresh Connection sends no ack at all.
    net::Connection fresh(0.0);
    Bytes const first = fresh.write_packets(1.0).front();
    net::ByteReader fresh_in(first);
    net::read_header(fresh_in, header);
    CHECK(!(header.flags & net::PacketHeader::kHasAck), "ack flag before receiving anything");
}

void test_truncated_payloads()
{
    net::Connection a(0.0);
    Bytes const m1 { 1, 2, 3, 4 };
    Bytes const m2(40, 5);
    Bytes const m3 { 9 };
    a.send(Channel::Reliable, m1);
    a.send(Channel::Unreliable, m2);
    a.send(Channel::Reliable, m3);
    Bytes const packet = a.write_packets(0.0).front();

    for (std::size_t length = net::kHeaderSize; length < packet.size(); ++length) {
        net::Connection b(0.0);
        net::ByteReader in(std::span<std::uint8_t const>(packet.data(), length));
        net::PacketHeader header;
        CHECK(net::read_header(in, header), "header of a %zu-byte prefix", length);
        std::vector<net::ReceivedMessage> out;
        bool const accepted = b.read_packet(header, in, 0.0, out);
        if (!accepted)
            CHECK(out.empty(), "rejected %zu-byte prefix still delivered %zu messages", length, out.size());
        for (auto const& message : out)
            CHECK(message.data == m1 || message.data == m2 || message.data == m3,
                "%zu-byte prefix delivered a damaged message", length);
    }

    // An unknown channel byte: the whole packet is refused.
    Bytes bad = packet;
    bad[net::kHeaderSize] = 7;
    net::Connection b(0.0);
    net::ByteReader in(bad);
    net::PacketHeader header;
    net::read_header(in, header);
    std::vector<net::ReceivedMessage> out;
    CHECK(!b.read_packet(header, in, 0.0, out) && out.empty(), "unknown channel accepted");
}

// --- Sessions --- //

void test_handshake()
{
    World world;
    auto& a = world.add_client("a");
    auto& b = world.add_client("b");
    CHECK(a.state() == net::Client::State::Connecting, "not connecting");
    CHECK(world.connect_all(1.0), "clients not connected within 1 s");
    CHECK(a.id() == 1 && b.id() == 2, "ids %u and %u", unsigned(a.id()), unsigned(b.id()));

    auto events = world.server->take_events();
    CHECK(events.size() == 2, "%zu server events", events.size());
    CHECK(world.server->clients() == std::vector<net::ClientId>({ 1, 2 }), "server's client list");
    CHECK(world.server->address(1) && *world.server->address(1) == "a", "client 1's address");

    auto client_events = a.take_events();
    CHECK(client_events.size() == 1 && client_events[0].kind == PeerEvent::Kind::Connected
            && client_events[0].client == 1,
        "client event");

    // Both ways, both channels.
    Bytes const hello { 'h', 'i' };
    CHECK(a.send(Channel::Reliable, hello), "client send refused");
    CHECK(world.server->send(2, Channel::Unreliable, hello), "server send refused");
    CHECK(!world.server->send(9, Channel::Unreliable, hello), "send to unknown client accepted");
    world.step();
    world.step();
    auto at_server = world.server->take_messages();
    CHECK(at_server.size() == 1 && at_server[0].client == 1 && at_server[0].channel == Channel::Reliable
            && at_server[0].data == hello,
        "server got %zu messages", at_server.size());
    auto at_b = b.take_messages();
    CHECK(at_b.size() == 1 && at_b[0].data == hello && at_b[0].channel == Channel::Unreliable,
        "client b got %zu messages", at_b.size());
    CHECK(a.take_messages().empty(), "client a got b's message");

    // A late, repeated ConnectRequest from a connected address gets the
    // same id again, not a second slot.
    world.network->deliver("server", { "a", net::control_packet(net::PacketType::ConnectRequest, net::kProtocolVersion) });
    world.step();
    CHECK(world.server->clients().size() == 2, "repeated request made a new client");
    CHECK(world.server->take_events().empty(), "repeated request raised an event");
}

void test_refusals()
{
    {
        World world;
        net::ConnectionConfig config;
        config.protocol_version = net::kProtocolVersion + 1;
        auto& client = world.add_client("future", {}, config);
        for (int i = 0; i < 10; ++i)
            world.step();
        auto events = client.take_events();
        CHECK(has_event(events, PeerEvent::Kind::Rejected, net::DisconnectReason::VersionMismatch),
            "other version not refused (state %d)", int(client.state()));
        CHECK(client.state() == net::Client::State::Disconnected, "still trying after a refusal");
        CHECK(world.server->clients().empty(), "server kept a client of another version");
    }
    {
        net::ServerConfig config;
        config.max_clients = 1;
        World world(config);
        auto& first = world.add_client("first");
        auto& second = world.add_client("second");
        for (int i = 0; i < 10; ++i)
            world.step();
        CHECK(first.state() == net::Client::State::Connected, "first client not in");
        CHECK(has_event(second.take_events(), PeerEvent::Kind::Rejected, net::DisconnectReason::ServerFull),
            "second client not refused as full");
        CHECK(world.server->clients().size() == 1, "%zu clients past the limit", world.server->clients().size());
    }
    {
        World world;
        auto& lonely = world.add_client("lonely");
        // Nobody answers at "server": the client gives up after the timeout.
        double const start = world.now;
        while (lonely.state() != net::Client::State::Disconnected && world.now - start < 10.0)
            world.step(1.0 / 60.0, false, true);
        CHECK(has_event(lonely.take_events(), PeerEvent::Kind::Disconnected, net::DisconnectReason::Timeout),
            "no timeout");
        CHECK(world.now - start > 4.9 && world.now - start < 5.2, "gave up after %.2f s", world.now - start);
    }
}

void test_heartbeat_and_timeout()
{
    World world;
    auto& client = world.add_client("idle");
    CHECK(world.connect_all(), "not connected");
    world.server->take_events();
    client.take_events();

    // Ten silent seconds: heartbeats keep both ends connected.
    for (int i = 0; i < 600; ++i)
        world.step();
    CHECK(client.state() == net::Client::State::Connected, "client dropped while idle");
    CHECK(world.server->clients().size() == 1, "server dropped an idle client");
    auto const* stats = client.stats();
    CHECK(stats && stats->packets_sent >= 70 && stats->packets_sent <= 130,
        "%llu packets in 10 idle seconds", stats ? (unsigned long long)stats->packets_sent : 0ull);

    // The server freezes: the client times out.
    for (int i = 0; i < 330; ++i)
        world.step(1.0 / 60.0, false, true);
    CHECK(has_event(client.take_events(), PeerEvent::Kind::Disconnected, net::DisconnectReason::Timeout),
        "client didn't time out");
    // Then the server comes back: it reads the heartbeats queued until the
    // client gave up, then hears nothing more and times it out.
    std::vector<PeerEvent> events;
    for (int i = 0; i < 400 && events.empty(); ++i) {
        world.step(1.0 / 60.0, true, false);
        events = world.server->take_events();
    }
    CHECK(has_event(events, PeerEvent::Kind::Disconnected, net::DisconnectReason::Timeout)
            && events.size() == 1 && events[0].client == 1,
        "server didn't time the client out");
    CHECK(world.server->clients().empty(), "timed out client still listed");
}

void test_patience()
{
    World world;
    auto& client = world.add_client("patient");
    CHECK(world.connect_all(), "not connected");
    world.server->take_events();
    client.take_events();
    client.set_patience(20.0);

    // The server freezes for 12 s: both are still there when it comes back.
    for (int i = 0; i < 720; ++i)
        world.step(1.0 / 60.0, false, true);
    CHECK(client.state() == net::Client::State::Connected, "it left a server frozen for 12 s");
    for (int i = 0; i < 60; ++i)
        world.step();
    CHECK(client.state() == net::Client::State::Connected && world.server->clients().size() == 1, "lost when the server came back");
    CHECK(client.take_events().empty() && world.server->take_events().empty(), "something was told of it");

    // For good: it leaves all the same, later.
    double const start = world.now;
    while (client.state() != net::Client::State::Disconnected && world.now - start < 30.0)
        world.step(1.0 / 60.0, false, true);
    CHECK(world.now - start > 19.8 && world.now - start < 20.3, "gave up after %.2f s", world.now - start);

    // To connect, no longer than before.
    World nobody;
    auto& lonely = nobody.add_client("lonely");
    lonely.set_patience(20.0);
    while (lonely.state() != net::Client::State::Disconnected && nobody.now < 30.0)
        nobody.step(1.0 / 60.0, false, true);
    CHECK(nobody.now > 4.9 && nobody.now < 5.2, "gave up connecting after %.2f s", nobody.now);
}

void test_disconnect()
{
    World world;
    auto& leaving = world.add_client("leaving");
    auto& kicked = world.add_client("kicked");
    CHECK(world.connect_all(), "not connected");
    world.server->take_events();
    leaving.take_events();
    kicked.take_events();

    leaving.disconnect();
    CHECK(has_event(leaving.take_events(), PeerEvent::Kind::Disconnected, net::DisconnectReason::Local),
        "no local event on the leaving client");
    world.step();
    auto events = world.server->take_events();
    CHECK(events.size() == 1 && events[0].client == 1 && events[0].reason == net::DisconnectReason::Remote,
        "server didn't see client 1 leave");

    world.server->disconnect(2);
    events = world.server->take_events();
    CHECK(events.size() == 1 && events[0].reason == net::DisconnectReason::Local, "no local event on the server");
    world.step();
    CHECK(has_event(kicked.take_events(), PeerEvent::Kind::Disconnected, net::DisconnectReason::Remote),
        "kicked client wasn't told");
    CHECK(world.server->clients().empty(), "clients left on the server");

    // Behind a simulated delay, the goodbye still leaves when the client
    // is destroyed right after (the engine shutting down).
    {
        net::LinkConditions slow;
        slow.latency = 0.05;
        World delayed;
        delayed.add_client("slow", slow);
        CHECK(delayed.connect_all(), "slow client not connected");
        delayed.server->take_events();
        delayed.clients[0]->disconnect();
        delayed.clients.clear();
        delayed.step();
        auto bye = delayed.server->take_events();
        CHECK(bye.size() == 1 && bye[0].reason == net::DisconnectReason::Remote,
            "goodbye held by the simulator (%zu events)", bye.size());
    }

    // A client can connect again (and gets a fresh id).
    leaving.connect(world.now);
    for (int i = 0; i < 10; ++i)
        world.step();
    CHECK(leaving.state() == net::Client::State::Connected && leaving.id() == 3,
        "reconnected as %u", unsigned(leaving.id()));
}

void test_reliability_under_bad_network()
{
    World world;
    net::LinkConditions bad;
    bad.latency = 0.03;
    bad.jitter = 0.02;
    bad.loss = 0.3;
    bad.duplicate = 0.1;
    auto& client = world.add_client("far", bad);
    CHECK(world.connect_all(), "no connection through 30%% loss");

    constexpr std::uint32_t kCount = 300;
    std::uint32_t sent_up = 0;
    std::uint32_t sent_down = 0;
    std::uint32_t unreliable_sent = 0;
    std::vector<std::uint32_t> got_up, got_down;
    std::set<std::uint32_t> unreliable_got;
    bool unreliable_duplicated = false;

    double const end = world.now + 60.0;
    while (world.now < end && (got_up.size() < kCount || got_down.size() < kCount)) {
        for (int i = 0; i < 4 && sent_up < kCount; ++i)
            if (client.send(Channel::Reliable, u32_bytes(sent_up)))
                ++sent_up;
        for (int i = 0; i < 4 && sent_down < kCount; ++i)
            if (world.server->send(1, Channel::Reliable, u32_bytes(sent_down)))
                ++sent_down;
        client.send(Channel::Unreliable, u32_bytes(1000000 + unreliable_sent++));
        world.step();
        for (auto const& message : world.server->take_messages()) {
            if (message.channel == Channel::Reliable)
                got_up.push_back(read_u32(message.data));
            else if (!unreliable_got.insert(read_u32(message.data)).second)
                unreliable_duplicated = true;
        }
        for (auto const& message : client.take_messages())
            got_down.push_back(read_u32(message.data));
    }

    CHECK(got_up.size() == kCount, "server got %zu of %u reliable messages", got_up.size(), kCount);
    CHECK(got_down.size() == kCount, "client got %zu of %u reliable messages", got_down.size(), kCount);
    bool in_order = true;
    for (std::size_t i = 0; i < got_up.size(); ++i)
        in_order = in_order && got_up[i] == i;
    for (std::size_t i = 0; i < got_down.size(); ++i)
        in_order = in_order && got_down[i] == i;
    CHECK(in_order, "reliable messages out of order or duplicated");
    CHECK(!unreliable_duplicated, "an unreliable message arrived twice");
    CHECK(unreliable_got.size() < unreliable_sent && unreliable_got.size() > unreliable_sent / 3,
        "%zu of %u unreliable messages through 30%% loss", unreliable_got.size(), unreliable_sent);
    CHECK(client.state() == net::Client::State::Connected, "dropped on a bad link");
}

void test_rtt_and_loss()
{
    {
        World world;
        net::LinkConditions slow;
        slow.latency = 0.05; // 100 ms round trip
        auto& client = world.add_client("slow", slow);
        CHECK(world.connect_all(), "not connected");
        for (int i = 0; i < 3 * 240; ++i)
            world.step(1.0 / 240.0);
        float const client_rtt = client.stats()->rtt_ms;
        float const server_rtt = world.server->stats(1)->rtt_ms;
        CHECK(client_rtt > 95.0f && client_rtt < 115.0f, "client RTT %.1f ms for 100", client_rtt);
        CHECK(server_rtt > 95.0f && server_rtt < 115.0f, "server RTT %.1f ms for 100", server_rtt);
        CHECK(client.stats()->loss < 0.01f, "loss %.3f on a lossless link", client.stats()->loss);
    }
    {
        World world;
        net::LinkConditions lossy;
        lossy.loss = 0.2;
        auto& client = world.add_client("lossy", lossy);
        CHECK(world.connect_all(), "not connected");
        Bytes const tick { 0 };
        for (int i = 0; i < 60 * 30; ++i) {
            client.send(Channel::Unreliable, tick);
            world.server->send(1, Channel::Unreliable, tick);
            world.step();
        }
        float const loss = client.stats()->loss;
        CHECK(loss > 0.08f && loss < 0.35f, "measured %.2f loss for 0.2", loss);
    }
}

// Random and damaged datagrams at both ends, from strangers and from
// addresses they trust. Nothing may crash (ASan watches on Linux), and
// the server never goes past max_clients.
void test_fuzz()
{
    World world;
    auto& client = world.add_client("victim");
    CHECK(world.connect_all(), "not connected");

    net::MemoryTransport stranger(world.network, "stranger");
    net::MemoryTransport spoof(world.network, "server"); // send only

    std::mt19937 random(1234);
    auto byte = [&random] { return static_cast<std::uint8_t>(random() & 0xFF); };

    Bytes valid_payload;
    {
        net::Connection source(0.0);
        source.send(Channel::Reliable, Bytes { 1, 2, 3 });
        source.send(Channel::Unreliable, Bytes(30, 4));
        valid_payload = source.write_packets(0.0).front();
    }

    for (int i = 0; i < 20000; ++i) {
        Bytes data;
        switch (i % 4) {
        case 0: // pure noise
            data.resize(random() % 64);
            for (auto& b : data)
                b = byte();
            break;
        case 1: // a valid header, random rest
            data = net::control_packet(static_cast<net::PacketType>(1 + random() % 5), net::kProtocolVersion);
            data.resize(net::kHeaderSize);
            for (int extra = random() % 48; extra > 0; --extra)
                data.push_back(byte());
            break;
        default: // a real payload with a few bytes flipped
            data = valid_payload;
            for (int flips = 1 + random() % 4; flips > 0; --flips)
                data[random() % data.size()] = byte();
            data.resize(random() % (data.size() + 1));
            break;
        }
        if (i % 2 == 0)
            stranger.send("server", data);
        else
            spoof.send("victim", data);
        if (i % 50 == 0)
            world.step();
    }
    world.step();
    world.server->take_messages();
    client.take_messages();
    CHECK(world.server->clients().size() <= world.server->config().max_clients, "server past max_clients");
    CHECK(true, "survived the fuzzing");
}

// --- Options and the resource --- //

void test_options()
{
    auto offline = net::parse_options({ "--headless", "--game=bullethell" });
    CHECK(offline.mode == net::Mode::Offline && offline.error.empty(), "offline by default");

    auto server = net::parse_options({ "--server" });
    CHECK(server.mode == net::Mode::Server && server.port == net::kDefaultPort, "--server");
    auto port = net::parse_options({ "--server=4000", "--max-clients=2" });
    CHECK(port.mode == net::Mode::Server && port.port == 4000 && port.max_clients == 2, "--server=4000");

    auto client = net::parse_options({ "--connect=example.org:5000", "--net-latency=40", "--net-jitter=5", "--net-loss=2.5" });
    CHECK(client.mode == net::Mode::Client && client.server == "example.org:5000", "--connect");
    CHECK(client.conditions.latency == 0.04 && client.conditions.jitter == 0.005 && client.conditions.loss == 0.025,
        "link conditions %f %f %f", client.conditions.latency, client.conditions.jitter, client.conditions.loss);
    CHECK(client.interpolation < 0.0, "playback delay not adaptive by default");
    CHECK(net::parse_options({ "--connect=h", "--net-interp=off" }).interpolation == 0.0, "--net-interp=off");
    CHECK(net::parse_options({ "--connect=h", "--net-interp=80" }).interpolation == 0.08, "--net-interp=80");
    CHECK(net::parse_options({ "--connect=h", "--net-interp=auto" }).interpolation < 0.0, "--net-interp=auto");

    for (auto const& bad : std::vector<std::vector<std::string>> {
             { "--server=0" }, { "--server=70000" }, { "--server=abc" }, { "--connect=" },
             { "--net-loss=150" }, { "--net-latency=-3" }, { "--max-clients=0" },
             { "--net-interp=0" }, { "--net-interp=soon" },
             { "--server", "--connect=host" } }) {
        auto options = net::parse_options(bad);
        CHECK(!options.error.empty() && options.mode == net::Mode::Offline, "accepted %s", bad.front().c_str());
    }
}

void test_network_resource()
{
    auto memory = std::make_shared<net::MemoryNetwork>();
    net::Network offline;
    CHECK(offline.mode() == net::Mode::Offline && !offline.send(Channel::Reliable, Bytes { 1 }), "offline sends");
    offline.update(0.0);
    offline.flush(0.0);
    CHECK(offline.take_events().empty() && offline.summary().state.empty(), "offline did something");

    net::Network server(std::make_unique<net::Server>(std::make_unique<net::MemoryTransport>(memory, "server")));
    net::Network client(std::make_unique<net::Client>(std::make_unique<net::MemoryTransport>(memory, "c"), "server"), 0.0);
    CHECK(client.summary().state == "connecting", "client state %s", client.summary().state.c_str());

    double now = 0.0;
    for (int i = 0; i < 10; ++i) {
        now += 1.0 / 60.0;
        server.update(now);
        client.update(now);
        server.flush(now);
        client.flush(now);
    }
    auto summary = client.summary();
    CHECK(summary.mode == net::Mode::Client && summary.state == "connected" && summary.local_id == 1
            && summary.peers == 1 && summary.address == "server",
        "client summary %s %u", summary.state.c_str(), unsigned(summary.local_id));
    auto server_summary = server.summary();
    CHECK(server_summary.mode == net::Mode::Server && server_summary.peers == 1 && server_summary.address == "server",
        "server summary");

    CHECK(server.send(Channel::Reliable, Bytes { 42 }), "broadcast refused");
    CHECK(!client.send_to(1, Channel::Reliable, Bytes { 1 }), "send_to on a client");
    for (int i = 0; i < 3; ++i) {
        now += 1.0 / 60.0;
        server.update(now);
        client.update(now);
        server.flush(now);
        client.flush(now);
    }
    auto messages = client.take_messages();
    CHECK(messages.size() == 1 && messages[0].data == Bytes { 42 }, "broadcast not received");

    client.shutdown();
    server.update(now + 0.01);
    CHECK(has_event(server.take_events(), PeerEvent::Kind::Disconnected, net::DisconnectReason::Remote),
        "shutdown didn't say goodbye");

    // restart(): what a menu does to host, join and leave.
    server.set_status("left");
    server.restart(net::Options {}, now);
    CHECK(server.mode() == net::Mode::Offline && server.status() == "left", "restart offline");
    net::Options bad;
    bad.mode = net::Mode::Client;
    bad.server = "";
    bool threw = false;
    try {
        server.restart(bad, now);
    } catch (std::exception const&) {
        threw = true;
    }
    CHECK(threw && server.mode() == net::Mode::Offline && server.status() == "left", "restart to a bad address");
    net::Options host;
    host.mode = net::Mode::Server;
    host.port = 0;
    try {
        server.restart(host, now);
        CHECK(server.is_server() && server.status() == "left", "restart as a server");
        server.restart(net::Options {}, now);
        CHECK(server.mode() == net::Mode::Offline, "restart back offline");
    } catch (std::exception const& error) {
        CHECK(false, "restart as a server: %s", error.what());
    }
}

// --- Replication --- //

struct Team {
    std::uint8_t number = 0;
};

net::Replication make_replication()
{
    net::Replication replication;
    replication.add<ecs::Transform>(1, net::write_transform, net::read_transform);
    replication.add<Team>(2,
        [](Team const& team, net::ByteWriter& out) { out.u8(team.number); },
        [](net::ByteReader& in, Team& team) {
            team.number = in.u8();
            return in.ok() && in.remaining() == 0;
        });
    return replication;
}

void setup_registry(ecs::registry& reg)
{
    reg.register_component<ecs::Transform>();
    reg.register_component<Team>();
    reg.register_component<input::PlayerInput>();
    reg.register_component<net::Replicated>();
    reg.register_component<net::Owner>();
    reg.register_component<net::LocalAvatar>();
}

ecs::Transform at(float x, float y, float z)
{
    ecs::Transform transform;
    transform.set_local_position({ x, y, z });
    return transform;
}

bool transfer(net::Replication& from, ecs::registry& server, net::Replication& to, ecs::registry& client,
    std::uint32_t tick, net::ClientId me)
{
    for (auto const& message : from.write_snapshot(server, tick))
        to.receive_snapshot(message);
    return to.apply(client, me);
}

std::size_t copies(ecs::registry& reg)
{
    return reg.get_components<net::Replicated>().used_indices().size();
}

void test_replication()
{
    ecs::registry server;
    ecs::registry client;
    setup_registry(server);
    setup_registry(client);
    net::Replication sent = make_replication();
    net::Replication received = make_replication();

    ecs::entity const crate = server.create_entity(at(1.f, 2.f, 3.f), net::Replicated {}, Team { 7 });
    ecs::entity const player = server.create_entity(at(10.f, 0.f, 0.f), net::Replicated {}, net::Owner { 2 });
    server.create_entity(at(5.f, 5.f, 5.f)); // not replicated

    ecs::entity const avatar = client.create_entity(at(0.f, 0.f, 0.f), net::LocalAvatar {}, input::PlayerInput {});

    CHECK(transfer(sent, server, received, client, 1, 2), "first snapshot not applied");
    CHECK(sent.entity_count() == 2, "server replicated %zu entities", sent.entity_count());
    CHECK(client.alive_entity_count() == 2, "client has %zu entities (copy + avatar)", client.alive_entity_count());
    CHECK(copies(client) == 2, "%zu replicated entities on the client", copies(client));

    std::uint32_t const crate_id = server.get_components<net::Replicated>()[crate]->id;
    std::uint32_t const player_id = server.get_components<net::Replicated>()[player]->id;
    CHECK(crate_id != 0 && player_id != 0 && crate_id != player_id, "ids %u, %u", crate_id, player_id);

    auto copy = received.find(crate_id);
    CHECK(copy && client.get_components<ecs::Transform>()[*copy]->get_local_position() == Vec3(1.f, 2.f, 3.f),
        "crate's copy not where the crate is");
    CHECK(copy && client.get_components<Team>().contains(*copy) && client.get_components<Team>()[*copy]->number == 7,
        "crate's Team not replicated");
    CHECK(received.find(player_id) == avatar, "our player wasn't bound to the LocalAvatar");
    CHECK(client.get_components<ecs::Transform>()[avatar]->get_local_position() == Vec3(10.f, 0.f, 0.f),
        "avatar not moved to our player");
    CHECK(client.get_components<net::Owner>()[avatar]->client == 2, "avatar's owner");

    // The crate moves and loses its team.
    server.get_components<ecs::Transform>()[crate]->set_local_position({ 4.f, 4.f, 4.f });
    server.remove_component<Team>(crate);
    CHECK(transfer(sent, server, received, client, 2, 2), "second snapshot not applied");
    CHECK(client.get_components<ecs::Transform>()[*copy]->get_local_position() == Vec3(4.f, 4.f, 4.f), "move not applied");
    CHECK(!client.get_components<Team>().contains(*copy), "removed component still on the copy");

    // An older snapshot arriving late changes nothing.
    server.get_components<ecs::Transform>()[crate]->set_local_position({ 9.f, 9.f, 9.f });
    CHECK(!transfer(sent, server, received, client, 1, 2), "older snapshot applied");
    CHECK(client.get_components<ecs::Transform>()[*copy]->get_local_position() == Vec3(4.f, 4.f, 4.f), "older snapshot moved it");

    // Deleted on the server: deleted here, but the avatar stays.
    server.delete_entity(crate);
    server.delete_entity(player);
    CHECK(transfer(sent, server, received, client, 3, 2), "third snapshot not applied");
    CHECK(client.alive_entity_count() == 1 && client.is_entity_valid(avatar), "%zu entities left", client.alive_entity_count());
    CHECK(!client.get_components<net::Replicated>().contains(avatar), "avatar still bound to a deleted entity");
    CHECK(!received.find(crate_id) && !received.find(player_id), "deleted ids still known");

    // Another client doesn't take our player for itself.
    ecs::registry other;
    setup_registry(other);
    net::Replication other_received = make_replication();
    ecs::entity const other_avatar = other.create_entity(at(0.f, 0.f, 0.f), net::LocalAvatar {});
    server.create_entity(at(1.f, 1.f, 1.f), net::Replicated {}, net::Owner { 2 });
    CHECK(transfer(sent, server, other_received, other, 4, 3), "snapshot for client 3");
    CHECK(other.alive_entity_count() == 2 && !other.get_components<net::Replicated>().contains(other_avatar),
        "client 3 bound client 2's player to its avatar");
}

void test_snapshot_parts()
{
    ecs::registry server;
    ecs::registry client;
    setup_registry(server);
    setup_registry(client);
    net::Replication sent = make_replication();
    net::Replication received = make_replication();

    for (int i = 0; i < 300; ++i)
        server.create_entity(at(float(i), 0.f, 0.f), net::Replicated {}, Team { std::uint8_t(i) });
    auto messages = sent.write_snapshot(server, 10);
    CHECK(messages.size() >= 5, "300 entities in %zu messages", messages.size());
    for (auto const& message : messages)
        CHECK(message.size() <= net::Connection::kMaxMessageSize, "snapshot part of %zu bytes", message.size());

    // Every part but the first, in reverse order: not applied yet.
    for (std::size_t i = messages.size(); i-- > 1;)
        received.receive_snapshot(messages[i]);
    CHECK(!received.apply(client, 0), "applied without all its parts");
    received.receive_snapshot(messages[1]); // a duplicate changes nothing
    received.receive_snapshot(messages[0]);
    CHECK(received.apply(client, 0), "complete snapshot not applied");
    CHECK(copies(client) == 300, "%zu copies of 300", copies(client));
    CHECK(received.applied_tick() == 10, "applied tick %u", received.applied_tick());

    // An empty world empties the client.
    server.delete_all_entities();
    CHECK(transfer(sent, server, received, client, 11, 0), "empty snapshot not applied");
    CHECK(client.alive_entity_count() == 0, "%zu entities left", client.alive_entity_count());
}

void test_snapshot_garbage()
{
    ecs::registry server;
    ecs::registry client;
    setup_registry(server);
    setup_registry(client);
    net::Replication sent = make_replication();
    net::Replication received = make_replication();
    for (int i = 0; i < 5; ++i)
        server.create_entity(at(float(i), 0.f, 0.f), net::Replicated {}, Team { 1 });
    Bytes const valid = sent.write_snapshot(server, 1).front();

    std::mt19937 random(99);
    for (std::uint32_t i = 0; i < 5000; ++i) {
        Bytes data = valid;
        // Keep it a snapshot of a new tick, damage the rest.
        data[1] = static_cast<std::uint8_t>(i + 2);
        data[2] = static_cast<std::uint8_t>((i + 2) >> 8);
        for (int flips = 1 + random() % 6; flips > 0; --flips)
            data[5 + random() % (data.size() - 5)] = static_cast<std::uint8_t>(random());
        data.resize(5 + random() % (data.size() - 4));
        received.receive_snapshot(data);
        received.apply(client, 1);
    }
    for (int i = 0; i < 2000; ++i) {
        Bytes noise(random() % 40);
        for (auto& b : noise)
            b = static_cast<std::uint8_t>(random());
        received.receive_snapshot(noise);
        received.apply(client, 1);
    }
    CHECK(client.alive_entity_count() <= 5 + 1, "garbage created %zu entities", client.alive_entity_count());

}

Bytes transform_bytes(ecs::Transform const& transform)
{
    Bytes bytes;
    net::ByteWriter out(bytes);
    net::write_transform(transform, out);
    return bytes;
}

bool read_transform_bytes(Bytes const& bytes, ecs::Transform& transform)
{
    net::ByteReader in(bytes);
    return net::read_transform(in, transform);
}

void test_transform_encoding()
{
    // A position alone: flags and 3 floats.
    ecs::Transform const plain = at(1.5f, -2.f, 1000.25f);
    Bytes const short_form = transform_bytes(plain);
    CHECK(short_form.size() == 13, "a position alone takes %zu bytes", short_form.size());
    ecs::Transform read;
    read.set_local_rotation(glm::angleAxis(1.f, Vec3(0.f, 0.f, 1.f)));
    read.set_local_scale({ 3.f, 3.f, 3.f });
    CHECK(read_transform_bytes(short_form, read) && read == plain, "position alone not read back as it was");

    // Rotations on 48 bits: within a hundredth of a degree; positions and
    // scales exact.
    std::mt19937 random(7);
    std::uniform_real_distribution<float> unit(-1.f, 1.f);
    float worst = 0.f;
    for (int i = 0; i < 2000; ++i) {
        ecs::Transform transform;
        transform.set_local_position({ unit(random) * 500.f, unit(random) * 500.f, unit(random) * 500.f });
        Quat const rotation = glm::normalize(Quat { unit(random), unit(random), unit(random), unit(random) });
        transform.set_local_rotation(rotation);
        if (i % 3 == 1)
            transform.set_local_scale({ 2.5f, 2.5f, 2.5f });
        else if (i % 3 == 2)
            transform.set_local_scale({ 1.f, 2.f, 0.5f });
        Bytes const bytes = transform_bytes(transform);
        std::size_t const expected = i % 3 == 0 ? 19 : i % 3 == 1 ? 23 : 31;
        CHECK(bytes.size() == expected, "transform %d in %zu bytes, not %zu", i, bytes.size(), expected);
        ecs::Transform back;
        CHECK(read_transform_bytes(bytes, back), "transform %d not read back", i);
        CHECK(back.get_local_position() == transform.get_local_position()
                && back.get_local_scale() == transform.get_local_scale(),
            "transform %d: position or scale changed", i);
        // The angle between them (atan2: acos is too coarse near 1 in float).
        Quat const difference = glm::conjugate(rotation) * back.get_local_rotation();
        float const sine = glm::length(Vec3(difference.x, difference.y, difference.z));
        worst = std::max(worst, 2.f * std::atan2(sine, std::abs(difference.w)));
    }
    CHECK(worst < glm::radians(0.01f), "rotation off by up to %f degrees", glm::degrees(worst));

    // Refused: truncated, trailing bytes, unknown flags, non-finite values.
    ecs::Transform turned = at(1.f, 2.f, 3.f);
    turned.set_local_rotation(glm::angleAxis(0.5f, Vec3(1.f, 0.f, 0.f)));
    turned.set_local_scale({ 2.f, 2.f, 2.f });
    Bytes const valid = transform_bytes(turned);
    ecs::Transform scratch;
    for (std::size_t length = 0; length < valid.size(); ++length)
        CHECK(!read_transform_bytes(Bytes(valid.begin(), valid.begin() + length), scratch), "truncated (%zu) accepted", length);
    Bytes longer = valid;
    longer.push_back(0);
    CHECK(!read_transform_bytes(longer, scratch), "trailing bytes accepted");
    Bytes flags = valid;
    flags[0] |= 8;
    CHECK(!read_transform_bytes(flags, scratch), "unknown flag accepted");
    Bytes nan_position = valid;
    for (int i = 0; i < 4; ++i)
        nan_position[1 + i] = 0xFF;
    CHECK(!read_transform_bytes(nan_position, scratch), "NaN position accepted");
    Bytes infinite_scale = valid; // the uniform scale is its last 4 bytes
    std::uint32_t const infinity = 0x7F800000;
    for (int i = 0; i < 4; ++i)
        infinite_scale[valid.size() - 4 + i] = static_cast<std::uint8_t>(infinity >> (8 * i));
    CHECK(!read_transform_bytes(infinite_scale, scratch), "infinite scale accepted");

    // Blending: halfway in position, along the short arc in rotation.
    ecs::Transform from = at(0.f, 0.f, 0.f);
    ecs::Transform to = at(10.f, 0.f, 0.f);
    from.set_local_rotation(glm::angleAxis(glm::radians(10.f), Vec3(0.f, 0.f, 1.f)));
    to.set_local_rotation(-glm::angleAxis(glm::radians(30.f), Vec3(0.f, 0.f, 1.f))); // same rotation, other sign
    ecs::Transform mid;
    net::blend_transform(from, to, 0.5f, mid);
    float const angle = glm::degrees(glm::angle(mid.get_local_rotation()));
    CHECK(mid.get_local_position() == Vec3(5.f, 0.f, 0.f), "halfway position");
    CHECK(std::abs(angle - 20.f) < 0.01f || std::abs(angle - 340.f) < 0.01f, "halfway rotation at %f degrees", angle);

    // Teleported in between: one or the other, and it goes over the wire.
    ecs::Transform jumped = to;
    jumped.teleport({ 80.f, 0.f, 0.f });
    net::blend_transform(from, jumped, 0.9f, mid);
    CHECK(mid.get_local_position() == from.get_local_position(), "blended across a teleport");
    Bytes jumped_bytes = transform_bytes(jumped);
    ecs::Transform received = from;
    received.reset_dirty();
    CHECK(read_transform_bytes(jumped_bytes, received) && received.has_teleported()
        && received.get_local_position() == Vec3(80.f, 0.f, 0.f), "teleport not read back");
    received.reset_dirty();
    CHECK(read_transform_bytes(jumped_bytes, received) && !received.has_teleported(), "teleported again by the same state");
    jumped_bytes.pop_back();
    CHECK(!read_transform_bytes(jumped_bytes, received), "truncated teleport accepted");
}

// Every replicated entity of the server has a copy on the client, at the
// same place, with the same owner and team, and nothing else is copied.
bool same_world(ecs::registry& server, net::Replication& received, ecs::registry& client)
{
    auto& replicated = server.get_components<net::Replicated>();
    auto& owners = server.get_components<net::Owner>();
    auto& teams = server.get_components<Team>();
    std::size_t count = 0;
    for (auto index : replicated.used_indices()) {
        ecs::entity const e = server.entity_from_index(index);
        auto copy = received.find(replicated[index]->id);
        if (!copy || !client.is_entity_valid(*copy))
            return false;
        ++count;
        if (client.get_components<ecs::Transform>()[*copy]->get_local_position()
            != server.get_components<ecs::Transform>()[e]->get_local_position())
            return false;
        net::ClientId const owner = owners.contains(e) ? owners[e]->client : 0;
        if (client.get_components<net::Owner>()[*copy]->client != owner)
            return false;
        auto& copied_teams = client.get_components<Team>();
        if (teams.contains(e) != copied_teams.contains(*copy))
            return false;
        if (teams.contains(e) && teams[e]->number != copied_teams[*copy]->number)
            return false;
    }
    return count == received.entity_count();
}

void test_delta_snapshots()
{
    ecs::registry server;
    ecs::registry client;
    setup_registry(server);
    setup_registry(client);
    net::Replication sent = make_replication();
    net::Replication received = make_replication();
    net::ClientId const me = 2;

    std::vector<ecs::entity> crates;
    for (int i = 0; i < 500; ++i)
        crates.push_back(server.create_entity(at(float(i), 0.f, 0.f), net::Replicated {}, Team { std::uint8_t(i % 7) }));
    auto move = [&](int count) {
        for (int i = 0; i < count; ++i) {
            auto& transform = *server.get_components<ecs::Transform>()[crates[i]];
            transform.set_local_position(transform.get_local_position() + Vec3(0.f, 1.f, 0.f));
        }
    };

    // One tick: capture, send (unless it's lost), apply, acknowledge.
    std::uint32_t tick = 0;
    std::uint8_t flags = 0;
    auto step = [&](bool delivered) {
        sent.capture(server, ++tick);
        std::size_t bytes = 0;
        auto const& messages = sent.snapshot_for(me);
        flags = messages.front()[9];
        for (auto const& message : messages) {
            bytes += message.size();
            CHECK(message.size() <= net::Connection::kMaxMessageSize, "snapshot part of %zu bytes", message.size());
            if (delivered)
                received.receive_snapshot(message);
        }
        received.apply(client, me);
        sent.acknowledge(me, received.received_tick());
        return bytes;
    };

    std::size_t const whole = step(true);
    CHECK(flags == 0 && received.received_tick() == 1, "first snapshot: flags %u, tick %u", flags, received.received_tick());
    CHECK(same_world(server, received, client), "first snapshot: worlds differ");

    std::size_t const idle = step(true);
    CHECK(flags == 1 && idle < 30, "an idle tick: flags %u, %zu bytes", flags, idle);
    move(300);
    std::size_t const busy = step(true);
    CHECK(busy * 3 < whole * 2, "300 of 500 moving: %zu bytes, %zu whole", busy, whole);
    CHECK(same_world(server, received, client), "after a move: worlds differ");
    std::printf("  500 entities: %zu bytes whole, %zu idle, %zu with 300 moving\n", whole, idle, busy);

    // Every kind of change: deleted, created, changed, lost, new owner.
    server.delete_entity(crates[0]);
    server.create_entity(at(-1.f, -1.f, -1.f), net::Replicated {}, net::Owner { 5 }, Team { 4 });
    server.get_components<Team>()[crates[1]]->number = 99;
    server.remove_component<Team>(crates[2]);
    server.emplace_component<net::Owner>(crates[3], net::Owner { 3 });
    crates.erase(crates.begin());
    step(true);
    CHECK(flags == 1 && same_world(server, received, client), "after every kind of change: worlds differ");

    // Lost ticks: the next delta starts from the last one acknowledged.
    move(10);
    step(false);
    move(10);
    step(false);
    CHECK(received.received_tick() == tick - 2, "lost ticks rebuilt (%u)", received.received_tick());
    move(10);
    step(true);
    CHECK(flags == 1 && received.received_tick() == tick && same_world(server, received, client),
        "after lost ticks: worlds differ");

    // Nothing acknowledged for longer than the server remembers: whole.
    for (std::uint32_t i = 0; i <= net::Replication::kHistoryTicks; ++i)
        step(false);
    move(5);
    step(true);
    CHECK(flags == 0 && received.received_tick() == tick && same_world(server, received, client),
        "after a long silence: flags %u", flags);

    // A delta against a tick the client doesn't have is dropped, so it's
    // never acknowledged; forgotten, the client gets everything.
    ecs::registry stranger;
    setup_registry(stranger);
    net::Replication stranger_received = make_replication();
    sent.capture(server, ++tick);
    sent.acknowledge(9, tick - 1);
    sent.capture(server, ++tick);
    for (auto const& message : sent.snapshot_for(9))
        stranger_received.receive_snapshot(message);
    CHECK(stranger_received.received_tick() == 0, "delta against an unknown tick rebuilt");
    sent.forget(9);
    for (auto const& message : sent.snapshot_for(9))
        stranger_received.receive_snapshot(message);
    CHECK(stranger_received.apply(stranger, 9) && same_world(server, stranger_received, stranger),
        "whole snapshot after forget: worlds differ");

    // Time going back (a new game): everyone gets everything.
    sent.capture(server, 1);
    CHECK(sent.snapshot_for(me).front()[9] == 0, "delta after time went back");
}

// A server with an entity running along x (at x = tick) and client 2's
// player along y; a client playing them back.
struct PlaybackRig {
    ecs::registry server;
    ecs::registry client;
    net::Replication sent = make_replication();
    net::Replication received = make_replication();
    bool ready = (setup_registry(server), setup_registry(client), true);
    ecs::entity runner = server.create_entity(at(0.f, 0.f, 0.f), net::Replicated {}, Team { 1 });
    ecs::entity player = server.create_entity(at(0.f, 0.f, 0.f), net::Replicated {}, net::Owner { 2 });
    ecs::entity avatar = client.create_entity(at(0.f, 0.f, 0.f), net::LocalAvatar {}, input::PlayerInput {});

    // Tick `tick`, arriving at `arrival` (lost if < 0).
    void step(std::uint32_t tick, double arrival)
    {
        server.get_components<ecs::Transform>()[runner]->set_local_position({ float(tick), 0.f, 0.f });
        server.get_components<ecs::Transform>()[player]->set_local_position({ 0.f, float(tick), 0.f });
        sent.capture(server, tick);
        if (arrival >= 0.0)
            for (auto const& message : sent.snapshot_for(2))
                received.receive_snapshot(message, arrival);
        sent.acknowledge(2, received.received_tick());
    }

    std::optional<Vec3> runner_position()
    {
        auto copy = received.find(server.get_components<net::Replicated>()[runner]->id);
        if (!copy)
            return std::nullopt;
        return client.get_components<ecs::Transform>()[*copy]->get_local_position();
    }
    float avatar_y() { return client.get_components<ecs::Transform>()[avatar]->get_local_position().y; }
};

void test_playback()
{
    double const tick = 1.0 / 60.0;
    double const latency = 0.05;
    auto near = [](float a, double b) { return std::abs(a - b) < 1e-3; };

    PlaybackRig rig;
    for (std::uint32_t t = 1; t <= 10; ++t)
        rig.step(t, t * tick + latency);
    // Steady arrivals: the playback stays a tick and a quarter behind the
    // newest, between the two ticks before it.
    CHECK(rig.received.present(rig.client, 2, 10 * tick + latency, tick), "nothing applied");
    CHECK(std::abs(rig.received.playback_delay() - 1.25 * tick) < 1e-6, "delay %f", rig.received.playback_delay());
    CHECK(rig.received.applied_tick() == 8, "applied tick %u", rig.received.applied_tick());
    auto position = rig.runner_position();
    CHECK(position && near(position->x, 8.75), "runner at %f, not 8.75", position ? position->x : -1.f);
    CHECK(near(rig.avatar_y(), 8.75), "our player at %f, not 8.75", rig.avatar_y());

    // Half a tick later, the next tick in.
    rig.step(11, 11 * tick + latency);
    rig.received.present(rig.client, 2, 10.5 * tick + latency, tick);
    position = rig.runner_position();
    CHECK(position && near(position->x, 9.25), "runner at %f, not 9.25", position ? position->x : -1.f);

    // Created at tick 12: there once the playback reaches it.
    ecs::entity const late = rig.server.create_entity(at(100.f, 0.f, 0.f), net::Replicated {}, Team { 3 });
    rig.step(12, 12 * tick + latency);
    rig.step(13, 13 * tick + latency);
    rig.step(14, 14 * tick + latency);
    std::uint32_t const late_id = rig.server.get_components<net::Replicated>()[late]->id;
    rig.received.present(rig.client, 2, 13 * tick + latency, tick);
    CHECK(!rig.received.find(late_id), "shown before its tick");
    rig.received.present(rig.client, 2, 14 * tick + latency, tick);
    CHECK(rig.received.find(late_id).has_value(), "not shown at its tick");

    // Nothing newer (the server stalls): stays on the newest.
    rig.received.present(rig.client, 2, 20 * tick + latency, tick);
    position = rig.runner_position();
    CHECK(position && position->x == 14.f, "runner at %f past the newest tick", position ? position->x : -1.f);

    // A lost tick: blended across the gap.
    PlaybackRig gap;
    for (std::uint32_t t = 1; t <= 10; ++t)
        gap.step(t, t == 9 ? -1.0 : t * tick + latency);
    gap.received.present(gap.client, 2, 10 * tick + latency, tick);
    position = gap.runner_position();
    CHECK(position && position->x > 8.f && position->x < 10.f, "runner at %f across a lost tick", position ? position->x : -1.f);

    // Teleported at tick 10: before it until its time, then there, and told
    // as such so that it isn't drawn crossing either.
    PlaybackRig jump;
    for (std::uint32_t t = 1; t <= 9; ++t)
        jump.step(t, t * tick + latency);
    auto& runner = *jump.server.get_components<ecs::Transform>()[jump.runner];
    runner.teleport({ 0.f, 0.f, 0.f });
    for (std::uint32_t t = 10; t <= 12; ++t)
        jump.step(t, t * tick + latency);
    jump.server.get_components<ecs::Transform>()[jump.runner]->set_local_position({ 900.f, 0.f, 0.f });
    jump.sent.capture(jump.server, 13);
    for (auto const& message : jump.sent.snapshot_for(2))
        jump.received.receive_snapshot(message, 13 * tick + latency);
    jump.received.present(jump.client, 2, 10.75 * tick + latency, tick);
    auto copy_of = [&]() -> ecs::Transform& {
        return *jump.client.get_components<ecs::Transform>()[*jump.received.find(
            jump.server.get_components<net::Replicated>()[jump.runner]->id)];
    };
    copy_of().reset_dirty();
    CHECK(copy_of().teleports() == (jump.received.applied_tick() >= 10 ? 1 : 0), "teleport at the wrong tick");
    jump.received.present(jump.client, 2, 15 * tick + latency, tick);
    CHECK(near(copy_of().get_local_position().x, 900.0) && copy_of().teleports() == 1, "not where it ended up");

    // Jitter: snapshots up to 20 ms late push the playback 20 ms further back.
    PlaybackRig jitter;
    for (std::uint32_t t = 1; t <= 20; ++t)
        jitter.step(t, t * tick + latency + (t % 2 ? 0.02 : 0.0));
    jitter.received.present(jitter.client, 2, 20 * tick + latency, tick);
    CHECK(std::abs(jitter.received.playback_delay() - (1.25 * tick + 0.02)) < 1e-6,
        "delay %f with jitter", jitter.received.playback_delay());

    // A fixed delay is kept as given.
    PlaybackRig fixed;
    for (std::uint32_t t = 1; t <= 10; ++t)
        fixed.step(t, t * tick + latency);
    fixed.received.present(fixed.client, 2, 10 * tick + latency, tick, 0.05);
    position = fixed.runner_position();
    CHECK(position && near(position->x, 7.f), "runner at %f, 50 ms behind", position ? position->x : -1.f);
}

void test_input_messages()
{
    input::PlayerInput input;
    input.buttons = 0b101101;
    input.axes = { 1.5f, -2.f, 0.f, 3.25f };
    Bytes const message = net::write_input(input, 1234);
    CHECK(message.front() == net::kInputMessage, "kind %u", unsigned(message.front()));

    input::PlayerInput read;
    std::uint32_t tick = 0;
    CHECK(net::read_input(message, read, tick), "input not read back");
    CHECK(tick == 1234 && read.buttons == input.buttons && read.axes == input.axes, "input changed on the way");

    for (std::size_t length = 0; length < message.size(); ++length)
        CHECK(!net::read_input(std::span(message.data(), length), read, tick), "truncated input (%zu) accepted", length);
    Bytes longer = message;
    longer.push_back(0);
    CHECK(!net::read_input(longer, read, tick), "input with trailing bytes accepted");
    Bytes nan = net::write_input(input, 1);
    for (int i = 0; i < 4; ++i)
        nan[10 + i] = 0xFF;
    CHECK(!net::read_input(nan, read, tick), "NaN axis accepted");

    Bytes const ack = net::write_snapshot_ack(77);
    std::uint32_t acked = 0;
    CHECK(ack.front() == net::kSnapshotAckMessage && net::read_snapshot_ack(ack, acked) && acked == 77, "ack not read back");
    CHECK(!net::read_snapshot_ack(std::span(ack.data(), ack.size() - 1), acked), "truncated ack accepted");
    CHECK(!net::read_snapshot_ack(message, acked), "input taken for an ack");
}

// Every input, once each, whatever is lost.
void test_input_buffer()
{
    net::InputBuffer client;
    net::InputBuffer server;
    std::uint32_t taken = 0;
    int steps = 0;
    for (std::uint32_t tick = 100; tick < 400; ++tick) {
        input::PlayerInput input;
        input.buttons = tick;
        input.axes[0] = static_cast<float>(tick);
        input.tick = tick;
        client.sample(input);
        // One in two lost, and five in a row from time to time.
        if (tick % 2 == 0 && tick % 50 > 5) {
            std::vector<input::PlayerInput> received;
            CHECK(net::read_inputs(net::write_inputs(client.inputs), received) && received.back().buttons == tick, "inputs not read back");
            server.receive(received);
        }
        if (auto const next = server.next()) {
            CHECK(taken == 0 || next->tick == taken + 1 || next->tick == taken + 2, "%u after %u", unsigned(next->tick), taken);
            CHECK(next->axes[0] == static_cast<float>(next->tick), "another tick's axis");
            taken = static_cast<std::uint32_t>(next->tick);
            ++steps;
        }
    }
    CHECK(steps > 250 && server.inputs.size() <= net::InputBuffer::kMost, "%d steps, %zu waiting", steps, server.inputs.size());

    Bytes const message = net::write_inputs(client.inputs);
    std::vector<input::PlayerInput> received;
    for (std::size_t length = 0; length < message.size(); ++length)
        CHECK(!net::read_inputs(std::span(message.data(), length), received), "truncated inputs (%zu) accepted", length);
    Bytes many = message;
    many[1] = 200;
    CHECK(!net::read_inputs(many, received), "200 inputs accepted");
}

// What the client predicts isn't written over, on its own player only.
void test_keep_local()
{
    ecs::registry from, to;
    for (ecs::registry *reg : { &from, &to }) {
        reg->register_component<ecs::Transform>();
        reg->register_component<net::Replicated>();
        reg->register_component<net::Owner>();
        reg->register_component<net::LocalAvatar>();
    }
    net::Replication sent, shown;
    for (net::Replication *replication : { &sent, &shown }) {
        replication->add<ecs::Transform>(1, net::write_transform, net::read_transform);
        replication->keep_local(1);
    }
    for (net::ClientId const owner : { net::ClientId(1), net::ClientId(2) }) {
        ecs::entity const e = from.create_entity();
        from.emplace_component<ecs::Transform>(e).set_local_position({ 5.0f, 0.0f, 0.0f });
        from.emplace_component<net::Owner>(e, net::Owner { owner });
        from.emplace_component<net::Replicated>(e);
    }
    ecs::entity const avatar = to.create_entity();
    to.emplace_component<ecs::Transform>(avatar).set_local_position({ 9.0f, 0.0f, 0.0f });
    to.emplace_component<net::LocalAvatar>(avatar);
    for (auto const& message : sent.write_snapshot(from, 1))
        shown.receive_snapshot(message);
    CHECK(shown.apply(to, 1), "nothing applied");
    CHECK(to.get_components<ecs::Transform>()[avatar]->get_local_position().x == 9.0f, "the prediction is written over");
    int others = 0;
    for (auto const id : to.get_components<ecs::Transform>().used_indices())
        others += to.get_components<ecs::Transform>()[id]->get_local_position().x == 5.0f;
    CHECK(others == 1, "%d others", others);
}

// --- Real sockets --- //

void test_udp_loopback()
{
    CHECK(net::UdpTransport::resolve("127.0.0.1:4000") == "127.0.0.1:4000", "resolve numeric");
    CHECK(net::UdpTransport::resolve("127.0.0.1") == "127.0.0.1:" + std::to_string(net::kDefaultPort),
        "resolve without port");
    CHECK(net::UdpTransport::resolve("").empty(), "resolve empty");
    CHECK(net::UdpTransport::resolve("127.0.0.1:notaport").empty(), "resolve bad port");

    std::unique_ptr<net::UdpTransport> server_socket;
    std::unique_ptr<net::UdpTransport> client_socket;
    try {
        server_socket = std::make_unique<net::UdpTransport>(0);
        client_socket = std::make_unique<net::UdpTransport>(0);
    } catch (std::exception const& error) {
        CHECK(false, "can't open UDP sockets: %s", error.what());
        return;
    }
    std::uint16_t const port = server_socket->port();
    CHECK(port != 0, "server socket has no port");

    net::Server server(std::move(server_socket));
    net::Client client(std::move(client_socket), "127.0.0.1:" + std::to_string(port));
    client.connect(net::clock_seconds());

    bool echoed = false;
    bool sent = false;
    double const start = net::clock_seconds();
    while (!echoed && net::clock_seconds() - start < 3.0) {
        double const now = net::clock_seconds();
        server.update(now);
        client.update(now);
        if (client.state() == net::Client::State::Connected && !sent)
            sent = client.send(Channel::Reliable, Bytes { 'p', 'i', 'n', 'g' });
        for (auto const& message : server.take_messages())
            server.send(message.client, Channel::Reliable, message.data);
        for (auto const& message : client.take_messages())
            echoed = message.data == Bytes { 'p', 'i', 'n', 'g' };
        server.flush(now);
        client.flush(now);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(client.state() == net::Client::State::Connected, "no UDP connection on loopback");
    CHECK(echoed, "no echo over UDP");
    CHECK(client.stats() && client.stats()->rtt_ms < 100.0f, "loopback RTT %.1f ms",
        client.stats() ? client.stats()->rtt_ms : -1.0f);

    // Port already bound: a clear error, not a crash.
    bool threw = false;
    try {
        net::UdpTransport clash(port);
    } catch (std::exception const&) {
        threw = true;
    }
    CHECK(threw, "binding a taken port didn't throw");
    client.disconnect();
}

}

int main()
{
    struct Test {
        char const* name;
        void (*run)();
    };
    Test const tests[] = {
        { "bytes", test_bytes },
        { "header", test_header },
        { "sequence order", test_sequence_order },
        { "packet splitting", test_packet_splitting },
        { "acks", test_acks },
        { "truncated payloads", test_truncated_payloads },
        { "handshake", test_handshake },
        { "refusals", test_refusals },
        { "heartbeat and timeout", test_heartbeat_and_timeout },
        { "patience", test_patience },
        { "disconnect", test_disconnect },
        { "reliability under a bad network", test_reliability_under_bad_network },
        { "RTT and loss", test_rtt_and_loss },
        { "fuzz", test_fuzz },
        { "options", test_options },
        { "network resource", test_network_resource },
        { "replication", test_replication },
        { "snapshot parts", test_snapshot_parts },
        { "snapshot garbage", test_snapshot_garbage },
        { "transform encoding", test_transform_encoding },
        { "delta snapshots", test_delta_snapshots },
        { "playback", test_playback },
        { "input messages", test_input_messages },
        { "input buffer", test_input_buffer },
        { "kept local", test_keep_local },
        { "UDP loopback", test_udp_loopback },
    };
    for (auto const& test : tests) {
        int const before = g_failures;
        test.run();
        std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", test.name);
    }
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

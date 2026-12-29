#pragma once

#include "net/Protocol.hpp"
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

// Transports move datagrams between addresses and nothing more: no
// ordering, no reliability, no connection (Connection, Server and Client
// add those). An address is an opaque string the transport understands:
// "127.0.0.1:27015" for UDP, any name for the in-memory one.
namespace net {

struct Datagram {
    std::string from;
    Bytes data;
};

class ITransport {
public:
    virtual ~ITransport() = default;

    // Fire and forget: a datagram may be lost, duplicated or reordered.
    virtual void send(std::string const& to, std::span<std::uint8_t const> data) = 0;
    // Appends what arrived since the last call to `out`. Called from the
    // main thread; a transport with its own thread hands over here.
    virtual void receive(std::vector<Datagram>& out) = 0;
    // This end's address, as the other end sees it ("" if unknown).
    virtual std::string local_address() const = 0;
};

// Discards everything: the solo game's transport.
class NullTransport : public ITransport {
public:
    void send(std::string const&, std::span<std::uint8_t const>) override {}
    void receive(std::vector<Datagram>&) override {}
    std::string local_address() const override { return ""; }
};

// In-process "network" for the tests: every MemoryTransport attached to
// the same MemoryNetwork can reach the others by address, instantly and
// without loss (wrap one in a LinkSimulator for that). Thread-safe.
class MemoryNetwork {
public:
    void deliver(std::string const& to, Datagram datagram);
    void take(std::string const& address, std::vector<Datagram>& out);

private:
    std::mutex _mutex;
    std::unordered_map<std::string, std::deque<Datagram>> _queues;
};

class MemoryTransport : public ITransport {
public:
    MemoryTransport(std::shared_ptr<MemoryNetwork> network, std::string address);

    void send(std::string const& to, std::span<std::uint8_t const> data) override;
    void receive(std::vector<Datagram>& out) override;
    std::string local_address() const override { return _address; }

private:
    std::shared_ptr<MemoryNetwork> _network;
    std::string _address;
};

// A bad network in front of another transport, in both directions: each
// datagram is dropped with probability `loss`, or delayed by `latency`
// plus or minus up to `jitter` (so they can arrive out of order), and
// delivered twice with probability `duplicate`. Without it everything
// works on localhost and breaks on a real link.
struct LinkConditions {
    double latency = 0.0; // seconds, each way
    double jitter = 0.0;  // seconds, +/-
    double loss = 0.0;    // [0, 1]
    double duplicate = 0.0;

    bool active() const { return latency > 0.0 || jitter > 0.0 || loss > 0.0 || duplicate > 0.0; }
};

class LinkSimulator : public ITransport {
public:
    // `clock` gives the current time in seconds (the tests pass a fake
    // one); `seed` makes the drops repeatable.
    LinkSimulator(std::unique_ptr<ITransport> inner, LinkConditions conditions,
        std::function<double()> clock, std::uint32_t seed = 1);
    // Sends what it still holds right away, delay or not: a Disconnect
    // queued at shutdown must still leave.
    ~LinkSimulator() override;

    void send(std::string const& to, std::span<std::uint8_t const> data) override;
    void receive(std::vector<Datagram>& out) override;
    std::string local_address() const override { return _inner->local_address(); }

    LinkConditions const& conditions() const { return _conditions; }

private:
    struct Delayed {
        double due;
        std::string address; // destination (outgoing) or source (incoming)
        Bytes data;
    };

    // How many copies to deliver (0, 1 or 2), and when.
    int copies();
    double delay();

    std::unique_ptr<ITransport> _inner;
    LinkConditions _conditions;
    std::function<double()> _clock;
    std::mt19937 _random;
    std::vector<Delayed> _outgoing;
    std::vector<Delayed> _incoming;
};

// Another way than UDP to reach players, that a plugin brings (steam). Its
// addresses are "<scheme>:<what it understands>": "steam:7656...". A server
// is reached through UDP and through every carrier at once; a client uses
// the one its server's address names.
// `open` gives a new transport (`serving`: for a server, that anybody may
// write to first), or nullptr when it can't be used now.
using Carrier = std::function<std::unique_ptr<ITransport>(bool serving)>;
// Main thread only, as all that opens a Network. An empty one takes it away: a
// plugin does before it is unloaded.
void set_carrier(std::string const& scheme, Carrier open);
// The scheme of an address some carrier takes, "" for one of UDP.
std::string carrier_of(std::string const& address);
std::unique_ptr<ITransport> open_carrier(std::string const& scheme, bool serving);
std::vector<std::string> carriers();

// Several transports as one: what goes to "<scheme>:..." through that carrier,
// the rest through the first.
class JointTransport : public ITransport {
public:
    explicit JointTransport(std::unique_ptr<ITransport> first);
    void add(std::string const& scheme, std::unique_ptr<ITransport> transport);

    void send(std::string const& to, std::span<std::uint8_t const> data) override;
    void receive(std::vector<Datagram>& out) override;
    std::string local_address() const override { return _first->local_address(); }

private:
    std::unique_ptr<ITransport> _first;
    std::vector<std::pair<std::string, std::unique_ptr<ITransport>>> _others; // "steam:" and its own
};

// Real UDP sockets (standalone Asio), IPv4. The socket's I/O runs on a
// thread of its own: received datagrams wait in a locked queue until the
// main thread's receive(), and send() hands its copy to that thread. The
// ECS never sees a network lock.
class UdpTransport : public ITransport {
public:
    // Binds 0.0.0.0:`port` (0 = any free port: a client). Throws
    // std::runtime_error if the port can't be bound.
    explicit UdpTransport(std::uint16_t port = 0);
    ~UdpTransport() override;

    void send(std::string const& to, std::span<std::uint8_t const> data) override;
    void receive(std::vector<Datagram>& out) override;
    // "0.0.0.0:<port>": the bound port, for logs and tests.
    std::string local_address() const override;
    std::uint16_t port() const;

    // "host:port" (or "host", with kDefaultPort) resolved to the
    // "a.b.c.d:port" form datagrams from it will carry, "" if it can't be.
    static std::string resolve(std::string const& host_port);
    // This machine's address on its network, for a player to give to the
    // others. "" without a network.
    static std::string lan_address();

private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

}

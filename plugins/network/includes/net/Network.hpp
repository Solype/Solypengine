#pragma once

#include "net/Session.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// The network plugin's face to the engine and the game: launch options,
// and the net::Network resource that wraps this process's Server or
// Client (or nothing, offline).
namespace net {

enum class Mode {
    Offline, // solo: no socket at all
    Server,  // --server: dedicated (with --headless) or hosting a window
    Client,  // --connect=host[:port]
};

char const* to_string(Mode mode);

struct Options {
    Mode mode = Mode::Offline;
    std::uint16_t port = kDefaultPort; // server: UDP port to bind
    std::string server;                // client: "host" or "host:port"
    std::size_t max_clients = 4;
    LinkConditions conditions;         // --net-latency/jitter/loss
    // Client: how far behind the server it shows the world, in seconds
    // (Replication::present): < 0 adapts it, 0 shows each snapshot as soon
    // as it is whole, without blending.
    double interpolation = -1.0;
    std::string error;                 // set if an argument was invalid
};

// Reads the network options among the command line arguments (the others
// are ignored):
//   --server[=port]         serve on UDP `port` (default kDefaultPort)
//   --connect=host[:port]   join that server (or "steam:<id>", see Carrier)
//   --max-clients=N         server: refuse past N clients (default 4)
//   --net-latency=MS        added to each datagram, each way
//   --net-jitter=MS         +/- that much at random on top
//   --net-loss=PERCENT      drop that share of datagrams, each way
//   --net-interp=MS         client: show the world MS behind the server
//                           ("auto": adapted, the default; "off": at once)
// An invalid value, or both --server and --connect, sets `error` and
// leaves the mode Offline.
Options parse_options(std::vector<std::string> const& args);

// One line's worth of state for an overlay or a log.
struct NetworkSummary {
    Mode mode = Mode::Offline;
    // Client: "connecting", "connected" or "disconnected"; server: "listening".
    std::string state;
    std::string address; // client: the server's; server: ours
    ClientId local_id = 0;   // client: our id once connected
    std::size_t peers = 0;   // server: connected clients; client: 1 once connected
    float rtt_ms = 0.0f;     // client: to the server; server: the worst client's
    float loss = 0.0f;       // same, [0, 1]
    std::uint64_t bytes_sent = 0;
    std::uint64_t bytes_received = 0;
};

// Resource registered by the network plugin. Its systems call update()
// at the start of every tick (publishing net::PeerEvent and net::Message
// events) and flush() once per frame; the game only sends and reads.
class Network {
public:
    // Offline.
    Network() = default;
    // From the launch options: binds or resolves right away and, as a
    // client, starts connecting. Throws std::runtime_error when it can't
    // (port taken, unknown host). `now` as in Server/Client.
    Network(Options const& options, double now);
    // Around an existing session (tests, or a game building its own).
    explicit Network(std::unique_ptr<Server> server);
    Network(std::unique_ptr<Client> client, double now);

    Mode mode() const { return _mode; }
    bool is_server() const { return _mode == Mode::Server; }
    bool is_client() const { return _mode == Mode::Client; }

    void update(double now);
    void flush(double now);
    // Says goodbye: the server disconnects everyone, the client leaves.
    void shutdown();
    // Says goodbye (as shutdown), then starts over as `options` say: what a
    // game's menu does to host, join or leave. Throws as the constructor
    // does, and is then offline. Events and messages not taken are lost.
    void restart(Options const& options, double now);
    // A line for the player about the last session (why it ended), kept
    // across restart(): a game reloaded on leaving can still show it.
    std::string const& status() const { return _status; }
    void set_status(std::string status) { _status = std::move(status); }
    // The player accepted an invitation outside of the game (steam): the address
    // to join, once; "" for none. The game's menu decides what to do of it.
    void ask_to_join(std::string address) { _asked = std::move(address); }
    std::string take_asked() { return std::exchange(_asked, {}); }

    // Client: to the server. Server: to every client (broadcast).
    bool send(Channel channel, std::span<std::uint8_t const> data);
    // Server: to one client (false on a client, or for an unknown id).
    bool send_to(ClientId client, Channel channel, std::span<std::uint8_t const> data);
    void disconnect(ClientId client);
    // Client: see Client::set_patience. For this session only: restart()
    // forgets it. A server that freezes for less keeps its players.
    void set_patience(double seconds);

    std::vector<PeerEvent> take_events();
    std::vector<Message> take_messages();

    NetworkSummary summary() const;
    // Options::interpolation, as launched.
    double interpolation() const { return _interpolation; }

    Server* server() { return _server.get(); }
    Client* client() { return _client.get(); }

private:
    Mode _mode = Mode::Offline;
    std::unique_ptr<Server> _server;
    std::unique_ptr<Client> _client;
    std::string _status;
    std::string _asked;
    double _interpolation = -1.0;
};

// Seconds on the steady clock: the `now` the plugin's systems use.
double clock_seconds();

}

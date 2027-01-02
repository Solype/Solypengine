#pragma once

#include "net/Connection.hpp"
#include "net/Transport.hpp"
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Sessions on top of a transport: the handshake, client ids, heartbeats,
// timeouts and disconnection, then messages on the two channels of each
// Connection. Both sides are driven the same way, from one thread:
//
//   update(now)  reads what arrived: peer events and messages to take_*()
//   send(...)    queues messages
//   flush(now)   sends them, plus heartbeats and reliable resends
//
// `now` is any monotonic time in seconds (the plugin uses steady_clock;
// the tests a fake clock), the same one for every call.
//
// Handshake: the client repeats ConnectRequest (which carries its protocol
// version) every 0.25 s until the server answers ConnectAccept with its
// client id, or ConnectReject with a reason (other version, server full),
// or ConnectionConfig::timeout passes. The server answers a repeated
// request from a connected address with the same id again (its first
// answer was lost). Payload packets then flow both ways.
namespace net {

struct PeerEvent {
    enum class Kind {
        Connected,    // server: a client joined; client: we're in (client = our id)
        Disconnected, // gone, see reason (client side: from the server)
        Rejected,     // client only: the server refused us, see reason
    };
    Kind kind = Kind::Connected;
    ClientId client = 0;
    DisconnectReason reason = DisconnectReason::None;
};

struct Message {
    ClientId client = 0; // server: who sent it; client: 0 (the server)
    Channel channel = Channel::Unreliable;
    Bytes data;
};

struct ServerConfig : ConnectionConfig {
    std::size_t max_clients = 4;
};

class Server {
public:
    explicit Server(std::unique_ptr<ITransport> transport, ServerConfig const& config = {});

    void update(double now);
    void flush(double now);

    // false if there's no such client, or Connection::send refused it.
    bool send(ClientId client, Channel channel, std::span<std::uint8_t const> data);
    // To every connected client; false if any of them refused it.
    bool broadcast(Channel channel, std::span<std::uint8_t const> data);
    // Tells the client (Disconnect, sent a few times right away) and
    // forgets it. Its Disconnected event (reason Local) is in the next
    // take_events().
    void disconnect(ClientId client);
    void disconnect_all();

    std::vector<PeerEvent> take_events();
    std::vector<Message> take_messages();

    std::vector<ClientId> clients() const;
    ConnectionStats const* stats(ClientId client) const;
    std::string const* address(ClientId client) const;
    ITransport& transport() { return *_transport; }
    ServerConfig const& config() const { return _config; }

private:
    struct Peer {
        std::string address;
        Connection connection;
    };

    void on_datagram(Datagram const& datagram, double now);
    void send_raw(std::string const& to, Bytes const& packet);
    void drop(ClientId client, DisconnectReason reason, bool notify);

    std::unique_ptr<ITransport> _transport;
    ServerConfig _config;
    std::map<ClientId, Peer> _peers;
    std::map<std::string, ClientId> _by_address;
    ClientId _next_id = 1;
    std::vector<PeerEvent> _events;
    std::vector<Message> _messages;
};

class Client {
public:
    enum class State { Disconnected, Connecting, Connected };

    // `server` is an address `transport` understands (UdpTransport::
    // resolve gives one for UDP).
    Client(std::unique_ptr<ITransport> transport, std::string server, ConnectionConfig const& config = {});

    // Starts the handshake (Disconnected -> Connecting); no-op otherwise.
    void connect(double now);
    // Tells the server (if connected) and goes back to Disconnected.
    void disconnect();

    void update(double now);
    void flush(double now);

    // false unless Connected, or if Connection::send refused it.
    bool send(Channel channel, std::span<std::uint8_t const> data);

    std::vector<PeerEvent> take_events();
    std::vector<Message> take_messages();

    State state() const { return _state; }
    ClientId id() const { return _id; }
    std::string const& server_address() const { return _server; }
    // nullptr unless Connected.
    ConnectionStats const* stats() const;
    // How long the server may say nothing, once connected, before it is
    // taken for gone: ConnectionConfig::timeout until then, and always to
    // connect.
    void set_patience(double seconds) { _patience = seconds; }
    // Why the last session ended (None while it hasn't).
    DisconnectReason last_reason() const { return _last_reason; }
    ITransport& transport() { return *_transport; }

private:
    static constexpr double kRequestInterval = 0.25;

    void on_datagram(Datagram const& datagram, double now);
    void end(PeerEvent::Kind kind, DisconnectReason reason);

    std::unique_ptr<ITransport> _transport;
    std::string _server;
    ConnectionConfig _config;
    double _patience;
    State _state = State::Disconnected;
    ClientId _id = 0;
    double _connect_start = 0.0;
    double _last_request = -1e9;
    std::optional<Connection> _connection;
    DisconnectReason _last_reason = DisconnectReason::None;
    std::vector<PeerEvent> _events;
    std::vector<Message> _messages;
};

}

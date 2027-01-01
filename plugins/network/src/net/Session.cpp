#include "net/Session.hpp"
#include <utility>

namespace net {

namespace {

// A Disconnect is sent this many times at once: it isn't acked, and the
// other end would otherwise wait for its timeout.
constexpr int kDisconnectCopies = 3;

}

// --- Server --- //

Server::Server(std::unique_ptr<ITransport> transport, ServerConfig const& config)
    : _transport(std::move(transport))
    , _config(config)
{
}

void Server::update(double now)
{
    std::vector<Datagram> datagrams;
    _transport->receive(datagrams);
    for (auto const& datagram : datagrams)
        on_datagram(datagram, now);

    std::vector<ClientId> silent;
    for (auto const& [id, peer] : _peers)
        if (now - peer.connection.last_receive_time() > _config.timeout)
            silent.push_back(id);
    for (ClientId id : silent)
        drop(id, DisconnectReason::Timeout, false);
}

void Server::on_datagram(Datagram const& datagram, double now)
{
    ByteReader in(datagram.data);
    PacketHeader header;
    if (!read_header(in, header))
        return;

    auto const known = _by_address.find(datagram.from);
    switch (header.type) {
    case PacketType::ConnectRequest: {
        if (header.version != _config.protocol_version) {
            send_raw(datagram.from, control_packet(PacketType::ConnectReject, _config.protocol_version,
                static_cast<std::uint16_t>(DisconnectReason::VersionMismatch)));
            return;
        }
        if (known != _by_address.end()) {
            // Our ConnectAccept was lost: same answer again.
            Peer& peer = _peers.at(known->second);
            peer.connection.note_received(datagram.data.size(), now);
            Bytes const accept = control_packet(PacketType::ConnectAccept, _config.protocol_version, known->second);
            send_raw(datagram.from, accept);
            peer.connection.note_sent(accept.size(), now);
            return;
        }
        if (_peers.size() >= _config.max_clients) {
            send_raw(datagram.from, control_packet(PacketType::ConnectReject, _config.protocol_version,
                static_cast<std::uint16_t>(DisconnectReason::ServerFull)));
            return;
        }
        while (_next_id == 0 || _peers.contains(_next_id))
            ++_next_id;
        ClientId const id = _next_id++;
        Peer& peer = _peers.emplace(id, Peer { datagram.from, Connection(now, _config) }).first->second;
        _by_address[datagram.from] = id;
        peer.connection.note_received(datagram.data.size(), now);
        Bytes const accept = control_packet(PacketType::ConnectAccept, _config.protocol_version, id);
        send_raw(datagram.from, accept);
        peer.connection.note_sent(accept.size(), now);
        _events.push_back({ PeerEvent::Kind::Connected, id, DisconnectReason::None });
        return;
    }
    case PacketType::Payload: {
        if (known == _by_address.end() || header.version != _config.protocol_version)
            return;
        ClientId const id = known->second;
        std::vector<ReceivedMessage> received;
        if (_peers.at(id).connection.read_packet(header, in, now, received))
            for (auto& message : received)
                _messages.push_back({ id, message.channel, std::move(message.data) });
        return;
    }
    case PacketType::Disconnect:
        if (known != _by_address.end() && header.version == _config.protocol_version)
            drop(known->second, DisconnectReason::Remote, false);
        return;
    case PacketType::ConnectAccept:
    case PacketType::ConnectReject:
        return; // server -> client only
    }
}

void Server::flush(double now)
{
    for (auto& [id, peer] : _peers)
        for (auto const& packet : peer.connection.write_packets(now))
            _transport->send(peer.address, packet);
}

void Server::send_raw(std::string const& to, Bytes const& packet)
{
    _transport->send(to, packet);
}

bool Server::send(ClientId client, Channel channel, std::span<std::uint8_t const> data)
{
    auto it = _peers.find(client);
    return it != _peers.end() && it->second.connection.send(channel, data);
}

bool Server::broadcast(Channel channel, std::span<std::uint8_t const> data)
{
    bool all = true;
    for (auto& [id, peer] : _peers)
        all = peer.connection.send(channel, data) && all;
    return all;
}

void Server::drop(ClientId client, DisconnectReason reason, bool notify)
{
    auto it = _peers.find(client);
    if (it == _peers.end())
        return;
    if (notify) {
        Bytes const bye = control_packet(PacketType::Disconnect, _config.protocol_version);
        for (int i = 0; i < kDisconnectCopies; ++i)
            send_raw(it->second.address, bye);
    }
    _by_address.erase(it->second.address);
    _peers.erase(it);
    _events.push_back({ PeerEvent::Kind::Disconnected, client, reason });
}

void Server::disconnect(ClientId client)
{
    drop(client, DisconnectReason::Local, true);
}

void Server::disconnect_all()
{
    for (ClientId id : clients())
        disconnect(id);
}

std::vector<PeerEvent> Server::take_events()
{
    return std::exchange(_events, {});
}

std::vector<Message> Server::take_messages()
{
    return std::exchange(_messages, {});
}

std::vector<ClientId> Server::clients() const
{
    std::vector<ClientId> ids;
    for (auto const& [id, peer] : _peers)
        ids.push_back(id);
    return ids;
}

ConnectionStats const* Server::stats(ClientId client) const
{
    auto it = _peers.find(client);
    return it == _peers.end() ? nullptr : &it->second.connection.stats();
}

std::string const* Server::address(ClientId client) const
{
    auto it = _peers.find(client);
    return it == _peers.end() ? nullptr : &it->second.address;
}

// --- Client --- //

Client::Client(std::unique_ptr<ITransport> transport, std::string server, ConnectionConfig const& config)
    : _transport(std::move(transport))
    , _server(std::move(server))
    , _config(config)
    , _patience(config.timeout)
{
}

void Client::connect(double now)
{
    if (_state != State::Disconnected)
        return;
    _state = State::Connecting;
    _id = 0;
    _connect_start = now;
    _last_request = -1e9;
    _last_reason = DisconnectReason::None;
    _connection.reset();
}

void Client::disconnect()
{
    if (_state == State::Connected) {
        Bytes const bye = control_packet(PacketType::Disconnect, _config.protocol_version);
        for (int i = 0; i < kDisconnectCopies; ++i)
            _transport->send(_server, bye);
    }
    if (_state != State::Disconnected)
        end(PeerEvent::Kind::Disconnected, DisconnectReason::Local);
}

void Client::update(double now)
{
    std::vector<Datagram> datagrams;
    _transport->receive(datagrams);
    for (auto const& datagram : datagrams)
        if (datagram.from == _server)
            on_datagram(datagram, now);

    if (_state == State::Connecting && now - _connect_start > _config.timeout)
        end(PeerEvent::Kind::Disconnected, DisconnectReason::Timeout);
    else if (_state == State::Connected && now - _connection->last_receive_time() > _patience)
        end(PeerEvent::Kind::Disconnected, DisconnectReason::Timeout);
}

void Client::on_datagram(Datagram const& datagram, double now)
{
    ByteReader in(datagram.data);
    PacketHeader header;
    if (!read_header(in, header))
        return;

    switch (header.type) {
    case PacketType::ConnectAccept: {
        if (_state != State::Connecting || header.version != _config.protocol_version)
            return;
        ClientId const id = in.u16();
        if (!in.ok() || id == 0)
            return;
        _state = State::Connected;
        _id = id;
        _connection.emplace(now, _config);
        _connection->note_received(datagram.data.size(), now);
        _events.push_back({ PeerEvent::Kind::Connected, id, DisconnectReason::None });
        return;
    }
    case PacketType::ConnectReject: {
        // Whatever its version: telling us ours is wrong is its purpose.
        if (_state != State::Connecting)
            return;
        std::uint8_t const reason = in.u8();
        if (!in.ok())
            return;
        auto const why = reason == static_cast<std::uint8_t>(DisconnectReason::ServerFull)
            ? DisconnectReason::ServerFull
            : DisconnectReason::VersionMismatch;
        end(PeerEvent::Kind::Rejected, why);
        return;
    }
    case PacketType::Payload: {
        if (_state != State::Connected || header.version != _config.protocol_version)
            return;
        std::vector<ReceivedMessage> received;
        if (_connection->read_packet(header, in, now, received))
            for (auto& message : received)
                _messages.push_back({ 0, message.channel, std::move(message.data) });
        return;
    }
    case PacketType::Disconnect:
        if (_state == State::Connected && header.version == _config.protocol_version)
            end(PeerEvent::Kind::Disconnected, DisconnectReason::Remote);
        return;
    case PacketType::ConnectRequest:
        return; // client -> server only
    }
}

void Client::flush(double now)
{
    if (_state == State::Connecting && now - _last_request >= kRequestInterval) {
        _transport->send(_server, control_packet(PacketType::ConnectRequest, _config.protocol_version));
        _last_request = now;
    } else if (_state == State::Connected) {
        for (auto const& packet : _connection->write_packets(now))
            _transport->send(_server, packet);
    }
}

bool Client::send(Channel channel, std::span<std::uint8_t const> data)
{
    return _state == State::Connected && _connection->send(channel, data);
}

void Client::end(PeerEvent::Kind kind, DisconnectReason reason)
{
    _events.push_back({ kind, _id, reason });
    _state = State::Disconnected;
    _last_reason = reason;
    _id = 0;
    _connection.reset();
}

std::vector<PeerEvent> Client::take_events()
{
    return std::exchange(_events, {});
}

std::vector<Message> Client::take_messages()
{
    return std::exchange(_messages, {});
}

ConnectionStats const* Client::stats() const
{
    return _connection ? &_connection->stats() : nullptr;
}

}

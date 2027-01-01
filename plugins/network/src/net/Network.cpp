#include "net/Network.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <optional>
#include <stdexcept>

namespace net {

namespace {

// `text` as a number in [low, high], or nothing.
std::optional<double> parse_number(std::string const& text, double low, double high)
{
    double value = 0.0;
    auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc {} || end != text.data() + text.size() || value < low || value > high)
        return std::nullopt;
    return value;
}

// The value of `--name=value` if `arg` is that option.
std::optional<std::string> option_value(std::string const& arg, std::string const& name)
{
    std::string const prefix = name + "=";
    if (arg.starts_with(prefix))
        return arg.substr(prefix.size());
    return std::nullopt;
}

}

char const* to_string(Mode mode)
{
    switch (mode) {
    case Mode::Offline: return "offline";
    case Mode::Server: return "server";
    case Mode::Client: return "client";
    }
    return "unknown";
}

Options parse_options(std::vector<std::string> const& args)
{
    Options options;
    bool server = false;
    auto fail = [&options](std::string message) {
        if (options.error.empty())
            options.error = std::move(message);
    };

    for (auto const& arg : args) {
        if (arg == "--server") {
            server = true;
        } else if (auto value = option_value(arg, "--server")) {
            server = true;
            if (auto port = parse_number(*value, 1, 65535))
                options.port = static_cast<std::uint16_t>(*port);
            else
                fail("--server: invalid port \"" + *value + "\"");
        } else if (auto value = option_value(arg, "--connect")) {
            if (value->empty())
                fail("--connect: no address");
            options.server = *value;
        } else if (auto value = option_value(arg, "--max-clients")) {
            if (auto count = parse_number(*value, 1, 1000))
                options.max_clients = static_cast<std::size_t>(*count);
            else
                fail("--max-clients: invalid count \"" + *value + "\"");
        } else if (auto value = option_value(arg, "--net-latency")) {
            if (auto ms = parse_number(*value, 0, 10000))
                options.conditions.latency = *ms / 1000.0;
            else
                fail("--net-latency: invalid milliseconds \"" + *value + "\"");
        } else if (auto value = option_value(arg, "--net-jitter")) {
            if (auto ms = parse_number(*value, 0, 10000))
                options.conditions.jitter = *ms / 1000.0;
            else
                fail("--net-jitter: invalid milliseconds \"" + *value + "\"");
        } else if (auto value = option_value(arg, "--net-loss")) {
            if (auto percent = parse_number(*value, 0, 100))
                options.conditions.loss = *percent / 100.0;
            else
                fail("--net-loss: invalid percentage \"" + *value + "\"");
        } else if (auto value = option_value(arg, "--net-interp")) {
            if (*value == "auto")
                options.interpolation = -1.0;
            else if (*value == "off")
                options.interpolation = 0.0;
            else if (auto ms = parse_number(*value, 1, 1000))
                options.interpolation = *ms / 1000.0;
            else
                fail("--net-interp: invalid milliseconds \"" + *value + "\"");
        }
    }

    if (server && !options.server.empty())
        fail("--server and --connect are exclusive");
    if (!options.error.empty())
        return Options { .error = options.error };
    if (server)
        options.mode = Mode::Server;
    else if (!options.server.empty())
        options.mode = Mode::Client;
    return options;
}

namespace {

std::unique_ptr<ITransport> make_transport(Options const& options, std::uint16_t port)
{
    std::unique_ptr<ITransport> transport;
    if (options.mode == Mode::Client && !carrier_of(options.server).empty()) {
        transport = open_carrier(carrier_of(options.server), false);
        if (!transport)
            throw std::runtime_error("no way to reach \"" + options.server + "\" now");
    } else {
        transport = std::make_unique<UdpTransport>(port);
    }
    if (options.mode == Mode::Server && !carriers().empty()) {
        auto joint = std::make_unique<JointTransport>(std::move(transport));
        for (std::string const& scheme : carriers())
            if (auto other = open_carrier(scheme, true))
                joint->add(scheme, std::move(other));
        transport = std::move(joint);
    }
    if (options.conditions.active())
        transport = std::make_unique<LinkSimulator>(std::move(transport), options.conditions, clock_seconds,
            static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
    return transport;
}

}

Network::Network(Options const& options, double now)
    : _interpolation(options.interpolation)
{
    if (options.mode == Mode::Server) {
        ServerConfig config;
        config.max_clients = options.max_clients;
        _server = std::make_unique<Server>(make_transport(options, options.port), config);
        _mode = Mode::Server;
    } else if (options.mode == Mode::Client) {
        std::string const address = carrier_of(options.server).empty() ? UdpTransport::resolve(options.server) : options.server;
        if (address.empty())
            throw std::runtime_error("can't resolve \"" + options.server + "\"");
        _client = std::make_unique<Client>(make_transport(options, 0), address);
        _client->connect(now);
        _mode = Mode::Client;
    }
}

Network::Network(std::unique_ptr<Server> server)
    : _mode(Mode::Server)
    , _server(std::move(server))
{
}

Network::Network(std::unique_ptr<Client> client, double now)
    : _mode(Mode::Client)
    , _client(std::move(client))
{
    _client->connect(now);
}

void Network::update(double now)
{
    if (_server)
        _server->update(now);
    if (_client)
        _client->update(now);
}

void Network::flush(double now)
{
    if (_server)
        _server->flush(now);
    if (_client)
        _client->flush(now);
}

void Network::shutdown()
{
    if (_server)
        _server->disconnect_all();
    if (_client)
        _client->disconnect();
}

void Network::restart(Options const& options, double now)
{
    shutdown();
    flush(now);
    std::string status = std::move(_status);
    *this = Network();
    _status = std::move(status);
    if (options.mode != Mode::Offline) {
        Network started(options, now);
        started._status = std::move(_status);
        *this = std::move(started);
    }
}

bool Network::send(Channel channel, std::span<std::uint8_t const> data)
{
    if (_server)
        return _server->broadcast(channel, data);
    if (_client)
        return _client->send(channel, data);
    return false;
}

bool Network::send_to(ClientId client, Channel channel, std::span<std::uint8_t const> data)
{
    return _server && _server->send(client, channel, data);
}

void Network::disconnect(ClientId client)
{
    if (_server)
        _server->disconnect(client);
}

void Network::set_patience(double seconds)
{
    if (_client)
        _client->set_patience(seconds);
}

std::vector<PeerEvent> Network::take_events()
{
    if (_server)
        return _server->take_events();
    if (_client)
        return _client->take_events();
    return {};
}

std::vector<Message> Network::take_messages()
{
    if (_server)
        return _server->take_messages();
    if (_client)
        return _client->take_messages();
    return {};
}

NetworkSummary Network::summary() const
{
    NetworkSummary summary;
    summary.mode = _mode;
    if (_server) {
        summary.state = "listening";
        summary.address = _server->transport().local_address();
        for (ClientId id : _server->clients()) {
            ConnectionStats const* stats = _server->stats(id);
            ++summary.peers;
            summary.rtt_ms = std::max(summary.rtt_ms, stats->rtt_ms);
            summary.loss = std::max(summary.loss, stats->loss);
            summary.bytes_sent += stats->bytes_sent;
            summary.bytes_received += stats->bytes_received;
        }
    } else if (_client) {
        switch (_client->state()) {
        case Client::State::Disconnected: summary.state = "disconnected"; break;
        case Client::State::Connecting: summary.state = "connecting"; break;
        case Client::State::Connected: summary.state = "connected"; break;
        }
        summary.address = _client->server_address();
        summary.local_id = _client->id();
        if (ConnectionStats const* stats = _client->stats()) {
            summary.peers = 1;
            summary.rtt_ms = stats->rtt_ms;
            summary.loss = stats->loss;
            summary.bytes_sent = stats->bytes_sent;
            summary.bytes_received = stats->bytes_received;
        }
    }
    return summary;
}

double clock_seconds()
{
    using namespace std::chrono;
    static auto const start = steady_clock::now();
    return duration<double>(steady_clock::now() - start).count();
}

}

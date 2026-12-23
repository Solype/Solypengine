#include "net/Transport.hpp"
#include <asio.hpp>
#include <array>
#include <stdexcept>
#include <thread>

namespace net {

namespace {

std::string to_string(asio::ip::udp::endpoint const& endpoint)
{
    return endpoint.address().to_string() + ":" + std::to_string(endpoint.port());
}

}

struct UdpTransport::Impl {
    asio::io_context io;
    asio::executor_work_guard<asio::io_context::executor_type> work { io.get_executor() };
    asio::ip::udp::socket socket { io };
    asio::ip::udp::endpoint sender;
    std::array<std::uint8_t, 2048> buffer {};

    std::mutex mutex;
    std::vector<Datagram> received;
    // Destinations already parsed (send is called with the same few).
    std::unordered_map<std::string, asio::ip::udp::endpoint> endpoints;

    std::thread thread;

    void start_receive()
    {
        socket.async_receive_from(asio::buffer(buffer), sender,
            [this](std::error_code error, std::size_t size) {
                // Closed: aborted, or just after a datagram had come in.
                // Receiving again would fail at once, forever.
                if (error == asio::error::operation_aborted || !socket.is_open())
                    return;
                // Other errors (Windows reports an ICMP "port unreachable"
                // from an earlier send as connection_reset here) don't stop
                // the socket: keep listening.
                if (!error && size > 0) {
                    std::lock_guard lock(mutex);
                    received.push_back({ to_string(sender), Bytes(buffer.begin(), buffer.begin() + size) });
                }
                start_receive();
            });
    }
};

UdpTransport::UdpTransport(std::uint16_t port)
    : _impl(std::make_unique<Impl>())
{
    std::error_code error;
    _impl->socket.open(asio::ip::udp::v4(), error);
    if (!error)
        _impl->socket.bind(asio::ip::udp::endpoint(asio::ip::udp::v4(), port), error);
    if (error)
        throw std::runtime_error("UDP port " + std::to_string(port) + ": " + error.message());
    _impl->start_receive();
    _impl->thread = std::thread([impl = _impl.get()] { impl->io.run(); });
}

UdpTransport::~UdpTransport()
{
    asio::post(_impl->io, [impl = _impl.get()] {
        std::error_code ignored;
        impl->socket.close(ignored);
        impl->work.reset();
    });
    if (_impl->thread.joinable())
        _impl->thread.join();
}

void UdpTransport::send(std::string const& to, std::span<std::uint8_t const> data)
{
    asio::ip::udp::endpoint endpoint;
    {
        std::lock_guard lock(_impl->mutex);
        auto it = _impl->endpoints.find(to);
        if (it == _impl->endpoints.end()) {
            std::string const resolved = resolve(to);
            auto const colon = resolved.rfind(':');
            if (colon == std::string::npos)
                return;
            std::error_code error;
            auto address = asio::ip::make_address_v4(resolved.substr(0, colon), error);
            if (error)
                return;
            auto const port = static_cast<std::uint16_t>(std::stoi(resolved.substr(colon + 1)));
            it = _impl->endpoints.emplace(to, asio::ip::udp::endpoint(address, port)).first;
        }
        endpoint = it->second;
    }
    // The socket belongs to the I/O thread: hand it a copy.
    asio::post(_impl->io, [impl = _impl.get(), endpoint, packet = Bytes(data.begin(), data.end())] {
        std::error_code ignored;
        impl->socket.send_to(asio::buffer(packet), endpoint, 0, ignored);
    });
}

void UdpTransport::receive(std::vector<Datagram>& out)
{
    std::lock_guard lock(_impl->mutex);
    for (auto& datagram : _impl->received)
        out.push_back(std::move(datagram));
    _impl->received.clear();
}

std::uint16_t UdpTransport::port() const
{
    std::error_code error;
    auto endpoint = _impl->socket.local_endpoint(error);
    return error ? 0 : endpoint.port();
}

std::string UdpTransport::local_address() const
{
    return "0.0.0.0:" + std::to_string(port());
}

std::string UdpTransport::resolve(std::string const& host_port)
{
    std::string host = host_port;
    std::string port = std::to_string(kDefaultPort);
    if (auto colon = host_port.rfind(':'); colon != std::string::npos) {
        host = host_port.substr(0, colon);
        port = host_port.substr(colon + 1);
    }
    if (host.empty() || port.empty())
        return "";
    try {
        asio::io_context io;
        asio::ip::udp::resolver resolver(io);
        auto results = resolver.resolve(asio::ip::udp::v4(), host, port);
        if (results.empty())
            return "";
        return to_string(results.begin()->endpoint());
    } catch (std::exception const&) {
        return "";
    }
}

std::string UdpTransport::lan_address()
{
    // The one the system would send from. Connecting a UDP socket sends
    // nothing, and that address is nobody's (RFC 5737).
    asio::io_context io;
    asio::ip::udp::socket socket(io);
    std::error_code error;
    socket.connect(asio::ip::udp::endpoint(asio::ip::make_address_v4("192.0.2.1"), 9), error);
    auto const endpoint = error ? asio::ip::udp::endpoint() : socket.local_endpoint(error);
    return error || endpoint.address().is_unspecified() ? "" : endpoint.address().to_string();
}

}

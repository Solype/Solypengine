#include "net/Transport.hpp"
#include <map>
#include <utility>

namespace net {

namespace {

std::map<std::string, Carrier>& known()
{
    static std::map<std::string, Carrier> carriers;
    return carriers;
}

}

void set_carrier(std::string const& scheme, Carrier open)
{
    if (open)
        known()[scheme] = std::move(open);
    else
        known().erase(scheme);
}

std::string carrier_of(std::string const& address)
{
    std::string scheme = address.substr(0, address.find(':'));
    return scheme.size() < address.size() && known().contains(scheme) ? scheme : "";
}

std::unique_ptr<ITransport> open_carrier(std::string const& scheme, bool serving)
{
    auto const it = known().find(scheme);
    return it != known().end() ? it->second(serving) : nullptr;
}

std::vector<std::string> carriers()
{
    std::vector<std::string> schemes;
    for (auto const& [scheme, open] : known())
        schemes.push_back(scheme);
    return schemes;
}

JointTransport::JointTransport(std::unique_ptr<ITransport> first)
    : _first(std::move(first))
{
}

void JointTransport::add(std::string const& scheme, std::unique_ptr<ITransport> transport)
{
    _others.emplace_back(scheme + ":", std::move(transport));
}

void JointTransport::send(std::string const& to, std::span<std::uint8_t const> data)
{
    for (auto& [prefix, transport] : _others)
        if (to.starts_with(prefix))
            return transport->send(to, data);
    _first->send(to, data);
}

void JointTransport::receive(std::vector<Datagram>& out)
{
    _first->receive(out);
    for (auto& [prefix, transport] : _others)
        transport->receive(out);
}

}

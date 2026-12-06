#include "net/Transport.hpp"
#include <algorithm>

namespace net {

void MemoryNetwork::deliver(std::string const& to, Datagram datagram)
{
    std::lock_guard lock(_mutex);
    _queues[to].push_back(std::move(datagram));
}

void MemoryNetwork::take(std::string const& address, std::vector<Datagram>& out)
{
    std::lock_guard lock(_mutex);
    auto it = _queues.find(address);
    if (it == _queues.end())
        return;
    for (auto& datagram : it->second)
        out.push_back(std::move(datagram));
    it->second.clear();
}

MemoryTransport::MemoryTransport(std::shared_ptr<MemoryNetwork> network, std::string address)
    : _network(std::move(network))
    , _address(std::move(address))
{
}

void MemoryTransport::send(std::string const& to, std::span<std::uint8_t const> data)
{
    _network->deliver(to, Datagram { _address, Bytes(data.begin(), data.end()) });
}

void MemoryTransport::receive(std::vector<Datagram>& out)
{
    _network->take(_address, out);
}

LinkSimulator::LinkSimulator(std::unique_ptr<ITransport> inner, LinkConditions conditions,
    std::function<double()> clock, std::uint32_t seed)
    : _inner(std::move(inner))
    , _conditions(conditions)
    , _clock(std::move(clock))
    , _random(seed)
{
}

LinkSimulator::~LinkSimulator()
{
    for (auto const& d : _outgoing)
        _inner->send(d.address, d.data);
}

int LinkSimulator::copies()
{
    std::uniform_real_distribution<double> chance(0.0, 1.0);
    if (chance(_random) < _conditions.loss)
        return 0;
    return chance(_random) < _conditions.duplicate ? 2 : 1;
}

double LinkSimulator::delay()
{
    double jitter = 0.0;
    if (_conditions.jitter > 0.0)
        jitter = std::uniform_real_distribution<double>(-_conditions.jitter, _conditions.jitter)(_random);
    return std::max(0.0, _conditions.latency + jitter);
}

void LinkSimulator::send(std::string const& to, std::span<std::uint8_t const> data)
{
    double const now = _clock();
    for (int i = copies(); i > 0; --i)
        _outgoing.push_back({ now + delay(), to, Bytes(data.begin(), data.end()) });
}

void LinkSimulator::receive(std::vector<Datagram>& out)
{
    double const now = _clock();

    // Outgoing datagrams whose delay is over leave now.
    auto ready = std::stable_partition(_outgoing.begin(), _outgoing.end(),
        [now](Delayed const& d) { return d.due > now; });
    for (auto it = ready; it != _outgoing.end(); ++it)
        _inner->send(it->address, it->data);
    _outgoing.erase(ready, _outgoing.end());

    // Incoming ones are held the same way before the caller sees them.
    std::vector<Datagram> arrived;
    _inner->receive(arrived);
    for (auto& datagram : arrived)
        for (int i = copies(); i > 0; --i)
            _incoming.push_back({ now + delay(), datagram.from, datagram.data });

    std::vector<Delayed> due;
    auto keep = std::stable_partition(_incoming.begin(), _incoming.end(),
        [now](Delayed const& d) { return d.due > now; });
    due.assign(std::make_move_iterator(keep), std::make_move_iterator(_incoming.end()));
    _incoming.erase(keep, _incoming.end());
    std::stable_sort(due.begin(), due.end(), [](Delayed const& a, Delayed const& b) { return a.due < b.due; });
    for (auto& d : due)
        out.push_back({ std::move(d.address), std::move(d.data) });
}

}

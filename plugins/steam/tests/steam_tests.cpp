// The steam plugin against tests/mock_steam.cpp, given as argument: opening the
// library or not, a server reached through it and by UDP at once, invitations.
// Run with `ctest --test-dir build`.
#include "net/Network.hpp"
#include "steam/Api.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unistd.h>

namespace {

int g_failures = 0;

#define CHECK(condition)                                                          \
    do {                                                                          \
        bool const passed = static_cast<bool>(condition);                         \
        g_failures += !passed;                                                    \
        std::printf("%s %s:%d %s\n", passed ? "[ ok ]" : "[FAIL]", "steam_tests", __LINE__, #condition); \
    } while (false)

namespace fs = std::filesystem;

// A library of its own for each account: they keep their state in it.
struct Account {
    fs::path file;
    std::shared_ptr<steam::Api> api;
    void* library = nullptr;

    Account(fs::path const& mock, std::uint64_t id)
        : file(fs::temp_directory_path() / ("mock_steam_" + std::to_string(id) + ".so"))
    {
        fs::copy_file(mock, file, fs::copy_options::overwrite_existing);
        setenv("MOCK_STEAM_ID", std::to_string(id).c_str(), 1);
        std::string error;
        api = steam::Api::open(file.string(), error);
        unsetenv("MOCK_STEAM_ID");
        library = dlopen(file.c_str(), RTLD_NOW);
    }
    ~Account()
    {
        api.reset();
        fs::remove(file);
    }
    std::string presence(char const* key) const
    {
        return reinterpret_cast<char const* (*)(char const*)>(dlsym(library, "mock_presence"))(key);
    }
};

bool until(std::function<bool()> const& done, std::function<void()> const& step)
{
    for (int i = 0; i < 300 && !done(); ++i) {
        step();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return done();
}

}

int main(int argc, char** argv)
{
    if (argc < 2 || !std::strcmp(argv[1], "--help") || !std::strcmp(argv[1], "-h")) {
        std::printf("usage: steam_tests MOCK\n  MOCK  the stand-in for Steam's library, libmock_steam.so\n"
                    "example: steam_tests build/plugins/steam/libmock_steam.so\n");
        return argc < 2;
    }
    fs::path const mock = argv[1];
    // Two of them at once, on one machine, don't meet.
    std::uint64_t const base = 76561190000000000ULL + static_cast<std::uint64_t>(getpid()) * 10;

    CHECK(steam::account_of("steam:76561190000000001") == 76561190000000001ULL);
    CHECK(steam::account_of("steam:") == 0 && steam::account_of("steam:12x") == 0 && steam::account_of("127.0.0.1:27015") == 0);

    std::string error;
    CHECK(!steam::Api::open("/nowhere/libsteam_api.so", error) && !error.empty());
    CHECK(!steam::Api::open(mock.string(), error) && error == "no account");

    {
        Account host(mock, base + 1), guest(mock, base + 2), stranger(mock, base + 3);
        CHECK(host.api && guest.api && stranger.api);
        if (!host.api || !guest.api || !stranger.api)
            return 1;
        CHECK(host.api->address() == "steam:" + std::to_string(base + 1) && host.api->name() == "Somebody");

        // Nothing that takes such an address yet.
        CHECK(net::carrier_of(host.api->address()).empty());
        std::shared_ptr<steam::Api> current = host.api;
        net::set_carrier("steam", [&current](bool serving) { return current->open_transport(serving); });
        CHECK(net::carrier_of(host.api->address()) == "steam" && net::carrier_of("localhost:27015").empty());

        net::Options serve;
        serve.mode = net::Mode::Server;
        serve.port = static_cast<std::uint16_t>(20000 + getpid() % 20000);
        net::Network server(serve, net::clock_seconds());

        current = guest.api;
        net::Options join;
        join.mode = net::Mode::Client;
        join.server = host.api->address();
        net::Network client(join, net::clock_seconds());
        net::Options join_udp = join;
        join_udp.server = "127.0.0.1:" + std::to_string(serve.port);
        net::Network by_udp(join_udp, net::clock_seconds());

        std::vector<net::Message> at_server, at_client;
        auto const step = [&] {
            host.api->update();
            guest.api->update();
            for (net::Network* one : { &server, &client, &by_udp })
                one->update(net::clock_seconds());
            for (auto& message : server.take_messages())
                at_server.push_back(message);
            for (auto& message : client.take_messages())
                at_client.push_back(message);
            for (net::Network* one : { &server, &client, &by_udp })
                one->flush(net::clock_seconds());
        };
        CHECK(until([&] { return client.summary().state == "connected" && by_udp.summary().state == "connected"; }, step));
        CHECK(server.summary().peers == 2 && client.summary().address == host.api->address());

        net::Bytes const words(900, 0x7a);
        client.send(net::Channel::Reliable, words);
        server.send(net::Channel::Reliable, net::Bytes{ 0x7b, 1, 2 });
        CHECK(until([&] { return !at_server.empty() && !at_client.empty(); }, step));
        CHECK(!at_server.empty() && at_server.front().data == words);
        CHECK(!at_client.empty() && at_client.front().data == (net::Bytes{ 0x7b, 1, 2 }));

        // Who writes to a client first is not let in.
        auto const uninvited = stranger.api->open_transport(false);
        uninvited->send(guest.api->address(), net::Bytes{ 1, 2, 3 });
        guest.api->update();
        std::vector<net::Datagram> got;
        guest.api->open_transport(false)->receive(got);
        CHECK(got.empty());

        client.shutdown();
        CHECK(until([&] { return server.summary().peers == 1; }, step));

        host.api->show("Hosting a game", "--connect=" + host.api->address());
        CHECK(host.presence("connect") == "--connect=" + host.api->address() && host.presence("status") == "Hosting a game");
        host.api->show("", "");
        CHECK(host.presence("connect").empty());
        reinterpret_cast<void (*)(char const*)>(dlsym(guest.library, "mock_ask_to_join"))("--connect=steam:5");
        CHECK(guest.api->update() == "--connect=steam:5" && guest.api->update().empty());

        net::set_carrier("steam", {});
        CHECK(net::carriers().empty());
        current.reset();
    }
    std::printf("%s\n", g_failures == 0 ? "all passed" : "FAILED");
    return g_failures != 0;
}

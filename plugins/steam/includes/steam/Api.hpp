#pragma once

#include "net/Transport.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Steam's own library (libsteam_api.so, steam_api64.dll), opened while the game
// runs through its C functions: nothing of it is needed to build. It comes with
// the Steamworks SDK (redistributable_bin/), to be put next to the engine.
namespace steam {

class Api : public std::enable_shared_from_this<Api> {
public:
    // `path`: that library and no other; "": next to the engine, then where the
    // system looks. nullptr, and why in `error` ("" when there is no library
    // at all): Steam isn't running, or doesn't know which game this is.
    static std::shared_ptr<Api> open(std::string const& path, std::string& error);
    ~Api();
    Api(Api const&) = delete;
    Api& operator=(Api const&) = delete;

    std::uint64_t id() const;   // of the player's account
    std::string name() const;
    // "steam:<id>", what the others connect to.
    std::string address() const;

    // Once a frame: what Steam has to say. Lets in who writes to a server, and
    // returns what a friend's "Join" or an invitation accepted asks for: the
    // value the other game gave show_joinable, "" for none.
    std::string update();

    // What friends see of the game, and what they join ("" for nothing to join).
    void show(std::string const& status, std::string const& join);
    // Steam's window over the game, to choose whom to invite to `join`.
    void invite(std::string const& join);

    // Datagrams to and from other accounts, by Steam's relays when they can't
    // reach each other. One at a time.
    std::unique_ptr<net::ITransport> open_transport(bool serving);

private:
    class Transport;
    struct Functions;
    Api();

    std::unique_ptr<Functions> _steam;
};

// "steam:7656..." -> the account, 0 if it isn't one.
std::uint64_t account_of(std::string const& address);

}

#include "steam/Api.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstring>
#include <initializer_list>
#include <type_traits>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace steam {

namespace {

constexpr std::string_view kScheme = "steam:";

// What the functions below take, laid out as Valve documents it. Each system has
// its own packing.
#pragma pack(push, 1)
struct Identity {
    std::int32_t type = 0;
    std::int32_t size = 0;
    std::uint64_t account = 0;
    std::uint8_t rest[120]{};
};
#pragma pack(pop)
static_assert(sizeof(Identity) == 136);
constexpr std::int32_t kAccount = 16; // Identity::type

#ifdef _WIN32
#pragma pack(push, 8)
#else
#pragma pack(push, 4)
#endif
struct Callback {
    std::int32_t user;
    std::int32_t kind;
    std::uint8_t* data;
    std::int32_t size;
};
// Its first fields only: Steam makes them and frees them.
struct Message {
    void* data;
    std::int32_t size;
    std::uint32_t connection;
    Identity from;
};
#pragma pack(pop)
static_assert(sizeof(void*) != 8 || offsetof(Message, from) == 16);

constexpr int kJoinRequested = 337;     // GameRichPresenceJoinRequested_t: a friend's account, then 256 characters
constexpr int kSessionRequested = 1251; // SteamNetworkingMessagesSessionRequest_t: an Identity
constexpr int kChannel = 0;
// Not kept to be sent with the next one; a link that broke is made again.
constexpr int kSendFlags = 1 | 32;

Identity identity_of(std::uint64_t account)
{
    Identity identity;
    identity.type = kAccount;
    identity.size = sizeof(account);
    identity.account = account;
    return identity;
}

void* open_library(std::string const& path)
{
#ifdef _WIN32
    return reinterpret_cast<void*>(LoadLibraryA(path.c_str()));
#else
    return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
}

void* find(void* library, std::string const& name)
{
#ifdef _WIN32
    return reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(library), name.c_str()));
#else
    return dlsym(library, name.c_str());
#endif
}

}

struct Api::Functions {
    void* library = nullptr;
    bool started = false;
    std::int32_t pipe = 0;
    void* user = nullptr;
    void* friends = nullptr;
    void* messages = nullptr;
    std::atomic<bool> serving = false;
    std::string shown_status, shown_join;

    int (*init)(char*) = nullptr;
    void (*shutdown)() = nullptr;
    std::int32_t (*get_pipe)() = nullptr;
    void (*manual)() = nullptr;
    void (*run_frame)(std::int32_t) = nullptr;
    bool (*next)(std::int32_t, Callback*) = nullptr;
    void (*free_last)(std::int32_t) = nullptr;
    std::uint64_t (*account)(void*) = nullptr;
    char const* (*persona)(void*) = nullptr;
    bool (*set_presence)(void*, char const*, char const*) = nullptr;
    void (*invite)(void*, char const*) = nullptr;
    int (*send)(void*, Identity const&, void const*, std::uint32_t, int, int) = nullptr;
    int (*receive)(void*, int, Message**, int) = nullptr;
    bool (*accept)(void*, Identity const&) = nullptr;
    void (*release)(Message*) = nullptr;

    // Each release of the SDK numbers its interfaces anew; the functions used here
    // have been the same in all of them.
    void* newest(std::string const& accessor) const
    {
        for (int version = 40; version > 0; --version) {
            std::string number = std::to_string(version);
            number.insert(0, 3 - number.size(), '0');
            if (void* const found = find(library, accessor + "_v" + number))
                return reinterpret_cast<void* (*)()>(found)();
        }
        return nullptr;
    }

    bool load()
    {
        bool all = true;
        auto const get = [&](auto& function, char const* name) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(find(library, std::string("SteamAPI_") + name));
            all = all && function != nullptr;
        };
        get(init, "InitFlat");
        get(shutdown, "Shutdown");
        get(get_pipe, "GetHSteamPipe");
        get(manual, "ManualDispatch_Init");
        get(run_frame, "ManualDispatch_RunFrame");
        get(next, "ManualDispatch_GetNextCallback");
        get(free_last, "ManualDispatch_FreeLastCallback");
        get(account, "ISteamUser_GetSteamID");
        get(persona, "ISteamFriends_GetPersonaName");
        get(set_presence, "ISteamFriends_SetRichPresence");
        get(invite, "ISteamFriends_ActivateGameOverlayInviteDialogConnectString");
        get(send, "ISteamNetworkingMessages_SendMessageToUser");
        get(receive, "ISteamNetworkingMessages_ReceiveMessagesOnChannel");
        get(accept, "ISteamNetworkingMessages_AcceptSessionWithUser");
        get(release, "SteamNetworkingMessage_t_Release");
        return all;
    }
};

class Api::Transport : public net::ITransport {
public:
    Transport(std::shared_ptr<Api> api, bool serving)
        : _api(std::move(api))
        , _serving(serving)
    {
        // What was still on its way when the one before closed.
        std::vector<net::Datagram> late;
        receive(late);
        if (_serving)
            _api->_steam->serving = true;
    }

    ~Transport() override
    {
        if (_serving)
            _api->_steam->serving = false;
    }

    void send(std::string const& to, std::span<std::uint8_t const> data) override
    {
        if (std::uint64_t const account = account_of(to); account != 0) {
            Functions const& steam = *_api->_steam;
            steam.send(steam.messages, identity_of(account), data.data(), static_cast<std::uint32_t>(data.size()), kSendFlags, kChannel);
        }
    }

    void receive(std::vector<net::Datagram>& out) override
    {
        Functions const& steam = *_api->_steam;
        std::array<Message*, 64> batch;
        for (int count = static_cast<int>(batch.size()); count == static_cast<int>(batch.size());) {
            count = steam.receive(steam.messages, kChannel, batch.data(), static_cast<int>(batch.size()));
            for (int i = 0; i < count; ++i) {
                Message* const message = batch[static_cast<std::size_t>(i)];
                auto const* bytes = static_cast<std::uint8_t const*>(message->data);
                if (message->from.type == kAccount && message->size > 0)
                    out.push_back({ std::string(kScheme) + std::to_string(message->from.account), { bytes, bytes + message->size } });
                steam.release(message);
            }
        }
    }

    std::string local_address() const override { return _api->address(); }

private:
    std::shared_ptr<Api> _api;
    bool _serving;
};

Api::Api()
    : _steam(std::make_unique<Functions>())
{
}

// The library stays: Steam's has threads of its own.
Api::~Api()
{
    if (_steam->started)
        _steam->shutdown();
}

std::shared_ptr<Api> Api::open(std::string const& path, std::string& error)
{
    error.clear();
    std::shared_ptr<Api> api(new Api);
    Functions& steam = *api->_steam;
#ifdef _WIN32
    std::initializer_list<std::string> const usual{ "steam_api64.dll" };
#else
    std::initializer_list<std::string> const usual{ "./libsteam_api.so", "libsteam_api.so" };
#endif
    if (!path.empty()) {
        steam.library = open_library(path);
        if (!steam.library)
            error = "can't open " + path;
    } else {
        for (std::string const& one : usual)
            if (!steam.library)
                steam.library = open_library(one);
    }
    if (!steam.library)
        return nullptr;
    if (!steam.load()) {
        error = "its library is older than what is needed (SDK 1.59)";
        return nullptr;
    }
    std::array<char, 1024> why{};
    if (steam.init(why.data()) != 0) {
        why.back() = '\0';
        error = why.front() != '\0' ? why.data() : "it doesn't answer";
        return nullptr;
    }
    steam.started = true;
    steam.manual();
    steam.pipe = steam.get_pipe();
    steam.user = steam.newest("SteamAPI_SteamUser");
    steam.friends = steam.newest("SteamAPI_SteamFriends");
    steam.messages = steam.newest("SteamAPI_SteamNetworkingMessages_SteamAPI");
    if (!steam.user || !steam.friends || !steam.messages) {
        error = "it lacks what is needed";
        return nullptr;
    }
    return api;
}

std::uint64_t Api::id() const { return _steam->account(_steam->user); }

std::string Api::name() const
{
    char const* const name = _steam->persona(_steam->friends);
    return name ? name : "";
}

std::string Api::address() const { return std::string(kScheme) + std::to_string(id()); }

std::string Api::update()
{
    std::string asked;
    _steam->run_frame(_steam->pipe);
    for (Callback callback{}; _steam->next(_steam->pipe, &callback); _steam->free_last(_steam->pipe)) {
        auto const size = static_cast<std::size_t>(std::max(callback.size, 0));
        if (callback.kind == kSessionRequested && size >= sizeof(Identity)) {
            Identity from;
            std::memcpy(&from, callback.data, sizeof(from));
            // A client has written to its server first: nobody else is let in.
            if (_steam->serving)
                _steam->accept(_steam->messages, from);
        } else if (callback.kind == kJoinRequested && size > sizeof(std::uint64_t)) {
            char const* const text = reinterpret_cast<char const*>(callback.data) + sizeof(std::uint64_t);
            asked.assign(text, std::find(text, text + size - sizeof(std::uint64_t), '\0'));
        }
    }
    return asked;
}

void Api::show(std::string const& status, std::string const& join)
{
    // An empty value takes the key away.
    if (status != _steam->shown_status)
        _steam->set_presence(_steam->friends, "status", status.c_str());
    if (join != _steam->shown_join)
        _steam->set_presence(_steam->friends, "connect", join.c_str());
    _steam->shown_status = status;
    _steam->shown_join = join;
}

void Api::invite(std::string const& join) { _steam->invite(_steam->friends, join.c_str()); }

std::unique_ptr<net::ITransport> Api::open_transport(bool serving)
{
    return std::make_unique<Transport>(shared_from_this(), serving);
}

std::uint64_t account_of(std::string const& address)
{
    if (!address.starts_with(kScheme))
        return 0;
    std::uint64_t account = 0;
    char const* const end = address.data() + address.size();
    auto const [stop, error] = std::from_chars(address.data() + kScheme.size(), end, account);
    return error == std::errc() && stop == end ? account : 0;
}

}

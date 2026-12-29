// Stands in for Steam's library in the tests: the functions steam::Api takes from
// it, by the same names. The account is $MOCK_STEAM_ID when it starts; accounts
// reach each other by local sockets named after them, so also from one process
// to another. As Steam does, it keeps what a stranger sends until the game
// accepts them, or writes to them.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

namespace {

#pragma pack(push, 1)
struct Identity {
    std::int32_t type, size;
    std::uint64_t account;
    std::uint8_t rest[120];
};
#pragma pack(pop)
#pragma pack(push, 4)
struct Callback {
    std::int32_t user, kind;
    std::uint8_t* data;
    std::int32_t size;
};
struct Message {
    void* data;
    std::int32_t size;
    std::uint32_t connection;
    Identity from;
};
#pragma pack(pop)

std::mutex g_mutex;
std::uint64_t g_account = 0;
int g_socket = -1;
std::set<std::uint64_t> g_accepted, g_asked;
std::map<std::uint64_t, std::vector<std::vector<std::uint8_t>>> g_waiting;
std::deque<Message*> g_arrived;
std::deque<std::pair<int, std::vector<std::uint8_t>>> g_callbacks;
std::map<std::string, std::string> g_presence;
std::string g_invited;

sockaddr_un named(std::uint64_t account, socklen_t& size)
{
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::string const name = "mock_steam_" + std::to_string(account);
    std::memcpy(address.sun_path + 1, name.data(), name.size());
    size = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + 1 + name.size());
    return address;
}

Message* message_of(std::uint64_t from, std::vector<std::uint8_t> const& bytes)
{
    auto* message = new Message{};
    message->data = std::malloc(bytes.size() + 1);
    std::memcpy(message->data, bytes.data(), bytes.size());
    message->size = static_cast<std::int32_t>(bytes.size());
    message->from = { 16, 8, from, {} };
    return message;
}

void let_in(std::uint64_t account)
{
    g_accepted.insert(account);
    for (auto const& bytes : g_waiting[account])
        g_arrived.push_back(message_of(account, bytes));
    g_waiting.erase(account);
}

void pump()
{
    std::uint8_t buffer[4096];
    for (ssize_t got; (got = recv(g_socket, buffer, sizeof(buffer), MSG_DONTWAIT)) >= 8;) {
        std::uint64_t from;
        std::memcpy(&from, buffer, 8);
        std::vector<std::uint8_t> const bytes(buffer + 8, buffer + got);
        if (g_accepted.contains(from)) {
            g_arrived.push_back(message_of(from, bytes));
            continue;
        }
        g_waiting[from].push_back(bytes);
        if (g_asked.insert(from).second) {
            Identity const who{ 16, 8, from, {} };
            auto const* raw = reinterpret_cast<std::uint8_t const*>(&who);
            g_callbacks.push_back({ 1251, { raw, raw + sizeof(who) } });
        }
    }
}

int g_self = 0;

}

extern "C" {

int SteamAPI_InitFlat(char* why)
{
    char const* const account = std::getenv("MOCK_STEAM_ID");
    if (!account) {
        std::snprintf(why, 1024, "no account");
        return 2;
    }
    g_account = std::strtoull(account, nullptr, 10);
    g_socket = socket(AF_UNIX, SOCK_DGRAM, 0);
    socklen_t size;
    sockaddr_un const address = named(g_account, size);
    return bind(g_socket, reinterpret_cast<sockaddr const*>(&address), size) == 0 ? 0 : 1;
}
void SteamAPI_Shutdown() { close(g_socket); g_socket = -1; }
std::int32_t SteamAPI_GetHSteamPipe() { return 1; }
void SteamAPI_ManualDispatch_Init() {}
void SteamAPI_ManualDispatch_RunFrame(std::int32_t)
{
    std::lock_guard lock(g_mutex);
    pump();
}
bool SteamAPI_ManualDispatch_GetNextCallback(std::int32_t, Callback* callback)
{
    std::lock_guard lock(g_mutex);
    if (g_callbacks.empty())
        return false;
    auto& [kind, bytes] = g_callbacks.front();
    *callback = { 1, kind, bytes.data(), static_cast<std::int32_t>(bytes.size()) };
    return true;
}
void SteamAPI_ManualDispatch_FreeLastCallback(std::int32_t)
{
    std::lock_guard lock(g_mutex);
    g_callbacks.pop_front();
}
void* SteamAPI_SteamUser_v023() { return &g_self; }
void* SteamAPI_SteamFriends_v018() { return &g_self; }
void* SteamAPI_SteamNetworkingMessages_SteamAPI_v002() { return &g_self; }
std::uint64_t SteamAPI_ISteamUser_GetSteamID(void*) { return g_account; }
char const* SteamAPI_ISteamFriends_GetPersonaName(void*) { return "Somebody"; }
bool SteamAPI_ISteamFriends_SetRichPresence(void*, char const* key, char const* value)
{
    g_presence[key] = value;
    return true;
}
void SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialogConnectString(void*, char const* connect) { g_invited = connect; }
int SteamAPI_ISteamNetworkingMessages_SendMessageToUser(void*, Identity const& to, void const* data, std::uint32_t size, int, int)
{
    std::lock_guard lock(g_mutex);
    if (to.type != 16 || to.size != 8)
        return 8;
    let_in(to.account);
    std::vector<std::uint8_t> packet(8 + size);
    std::memcpy(packet.data(), &g_account, 8);
    std::memcpy(packet.data() + 8, data, size);
    socklen_t length;
    sockaddr_un const address = named(to.account, length);
    sendto(g_socket, packet.data(), packet.size(), MSG_DONTWAIT, reinterpret_cast<sockaddr const*>(&address), length);
    return 1;
}
int SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel(void*, int, Message** out, int most)
{
    std::lock_guard lock(g_mutex);
    pump();
    int count = 0;
    for (; count < most && !g_arrived.empty(); ++count) {
        out[count] = g_arrived.front();
        g_arrived.pop_front();
    }
    return count;
}
bool SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser(void*, Identity const& who)
{
    std::lock_guard lock(g_mutex);
    let_in(who.account);
    return true;
}
void SteamAPI_SteamNetworkingMessage_t_Release(Message* message)
{
    std::free(message->data);
    delete message;
}

// For the tests only.
char const* mock_presence(char const* key) { return g_presence[key].c_str(); }
char const* mock_invited() { return g_invited.c_str(); }
void mock_ask_to_join(char const* connect)
{
    std::lock_guard lock(g_mutex);
    std::vector<std::uint8_t> bytes(8 + 256);
    std::strncpy(reinterpret_cast<char*>(bytes.data()) + 8, connect, 255);
    g_callbacks.push_back({ 337, bytes });
}

}

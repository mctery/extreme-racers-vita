// Winsock inside the console: the engine plays every race as a client of its own server and sends the packets between the two
// to 127.0.0.1. They are handed over in memory here. Nothing leaves the Vita, and packets to other addresses are dropped.
#include <winapi/ws2_32.h>
#include <lib/guest.h>
#include <lib/winapp.h>
#include <platform/log.h>
#include <cstring>
#include <deque>
#include <map>
#include <vector>

#define ER_ARGS WinApplication* app, x86::CPU& cpu
#define ER_UNUSED RC_USE(app); RC_USE(cpu)

namespace win32 { namespace ws2_32
{

namespace
{

struct Packet { uint16_t port; std::vector<uint8_t> bytes; };       // port: the sender's, network order
struct Socket { uint16_t port = 0; std::deque<Packet> waiting; };
std::map<SOCKET, Socket> s_sockets;
SOCKET s_next = 0x100;
uint16_t s_anyPort = 49152;
const size_t MostWaiting = 256;

uint8_t* guest(x86::reg32 address) { return g_guestBase + address; }
Socket* find(SOCKET s) { const auto it = s_sockets.find(s); return it == s_sockets.end() ? nullptr : &it->second; }

}

int WSAStartup(ER_ARGS, WORD, x86::reg32 data)
{
    ER_UNUSED;
    memset(guest(data), 0, 400);
    const WORD version[2] = { 0x101, 0x101 };
    memcpy(guest(data), version, 4);
    return 0;
}
int WSACleanup(ER_ARGS) { ER_UNUSED; s_sockets.clear(); return 0; }

SOCKET socket(ER_ARGS, int, int, int)
{
    ER_UNUSED;
    s_sockets[++s_next];
    return s_next;
}
int closesocket(ER_ARGS, SOCKET s) { ER_UNUSED; return s_sockets.erase(s) ? 0 : -1; }

int bind(ER_ARGS, SOCKET s, x86::reg32 name, int)
{
    ER_UNUSED;
    Socket* own = find(s);
    uint16_t port;
    memcpy(&port, guest(name) + 2, 2);
    if (!own)
        return -1;
    if (!port)
        port = __builtin_bswap16(s_anyPort++);
    for (const auto& other : s_sockets)
        if (other.second.port == port)
            return -1;                          // taken: the engine tries the next one
    own->port = port;
    return 0;
}

int ioctlsocket(ER_ARGS, SOCKET s, LONG, x86::reg32) { ER_UNUSED; return find(s) ? 0 : -1; }       // always without waiting
int setsockopt(ER_ARGS, SOCKET s, int, int, x86::reg32, int) { ER_UNUSED; return find(s) ? 0 : -1; }

int sendto(ER_ARGS, SOCKET s, x86::reg32 buffer, int length, int, x86::reg32 to, int)
{
    ER_UNUSED;
    const Socket* own = find(s);
    if (!own || length < 0)
        return -1;
    uint16_t port;
    memcpy(&port, guest(to) + 2, 2);
    if (guest(to)[4] == 127)
        for (auto& other : s_sockets)
            if (other.second.port == port && other.second.waiting.size() < MostWaiting)
                other.second.waiting.push_back({ own->port, std::vector<uint8_t>(guest(buffer), guest(buffer) + length) });
    return length;
}

int recvfrom(ER_ARGS, SOCKET s, x86::reg32 buffer, int length, int, x86::reg32 from, x86::reg32 fromLength)
{
    ER_UNUSED;
    Socket* own = find(s);
    if (!own || own->waiting.empty())
        return -1;
    const Packet packet = std::move(own->waiting.front());
    own->waiting.pop_front();
    const int count = std::min(length, int(packet.bytes.size()));
    memcpy(guest(buffer), packet.bytes.data(), size_t(count));
    if (from)
    {
        uint8_t address[16] = { 2, 0, 0, 0, 127, 0, 0, 1 };
        memcpy(address + 2, &packet.port, 2);
        memcpy(guest(from), address, 16);
        const x86::reg32 size = 16;
        memcpy(guest(fromLength), &size, 4);
    }
    return count;
}

}}

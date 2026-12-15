#include "p2e/net.h"
#include "p2e/udp.h"

#ifdef _WIN32
#include <winsock2.h>
#else
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

namespace {
using namespace std::chrono_literals;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return false; } } while (0)

struct Socket {
    P2eUdpSocket value{};
    ~Socket() { p2e_udp_close(&value); }
};

bool same(const P2eUdpEndpoint& a, const P2eUdpEndpoint& b)
{
    return a.port == b.port && std::memcmp(a.address, b.address, sizeof a.address) == 0;
}

bool closesOnExec(const P2eUdpSocket& socket)
{
#ifdef _WIN32
    DWORD flags = 0;
    return GetHandleInformation(reinterpret_cast<HANDLE>(socket.descriptor), &flags) &&
           !(flags & HANDLE_FLAG_INHERIT);
#else
    const int flags = fcntl(static_cast<int>(socket.descriptor), F_GETFD);
    return flags >= 0 && (flags & FD_CLOEXEC);
#endif
}

P2eUdpResult receive(const P2eUdpSocket& socket, P2eUdpEndpoint& peer,
                     void* data, std::size_t capacity, std::size_t& length)
{
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    do {
        const auto status = p2e_udp_receive(&socket, &peer, data, capacity, &length);
        if (status != P2E_UDP_WOULD_BLOCK) return status;
        std::this_thread::sleep_for(1ms);
    } while (std::chrono::steady_clock::now() < deadline);
    return P2E_UDP_WOULD_BLOCK;
}

bool sendRaw(const P2eUdpSocket& socket, const P2eUdpEndpoint& peer, const char* data, unsigned length)
{
    sockaddr_in addr{};
#ifdef __APPLE__
    addr.sin_len = static_cast<uint8_t>(sizeof addr);
#endif
    addr.sin_family = AF_INET;
    addr.sin_port = htons(peer.port);
    std::memcpy(&addr.sin_addr, peer.address, sizeof peer.address);
    const auto* dest = reinterpret_cast<const sockaddr*>(&addr);
#ifdef _WIN32
    return sendto(static_cast<SOCKET>(socket.descriptor), data, static_cast<int>(length),
                  0, dest, static_cast<int>(sizeof addr)) == static_cast<int>(length);
#else
    return sendto(static_cast<int>(socket.descriptor), data, length, 0, dest, sizeof addr) ==
           static_cast<ssize_t>(length);
#endif
}

bool exercise()
{
    const P2eUdpEndpoint requested{{127, 0, 0, 1}, 0};
    const P2eUdpEndpoint marker{{1, 2, 3, 4}, 999};
    Socket client, server, duplicate;
    P2eUdpEndpoint a{}, b{}, peer = marker;
    std::array<char, P2E_NET_MAX_BYTES + 2u> payload{}, data{};
    std::size_t length = 9999;
    for (std::size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<char>(32u + (i % 64u));
    data.fill('x');
    const auto untouched = data;

    CHECK(p2e_udp_open(&client.value, &requested) == P2E_UDP_OK);
    CHECK(p2e_udp_open(&server.value, &requested) == P2E_UDP_OK);
    CHECK(closesOnExec(client.value) && closesOnExec(server.value));
    CHECK(p2e_udp_local(&client.value, &a) == P2E_UDP_OK && a.port);
    CHECK(p2e_udp_local(&server.value, &b) == P2E_UDP_OK && b.port && a.port != b.port);
    CHECK(std::memcmp(b.address, requested.address, sizeof b.address) == 0);
    CHECK(p2e_udp_open(&duplicate.value, &b) == P2E_UDP_ERROR && !duplicate.value.open);
    CHECK(p2e_udp_open(&client.value, &requested) == P2E_UDP_INVALID);
    CHECK(p2e_udp_receive(&server.value, &peer, data.data(), data.size(), &length) == P2E_UDP_WOULD_BLOCK);
    CHECK(length == 9999 && same(peer, marker) && data == untouched);
    CHECK(p2e_udp_send(&client.value, &b, payload.data(), 0) == P2E_UDP_INVALID);
    CHECK(p2e_udp_send(&client.value, &b, payload.data(), payload.size()) == P2E_UDP_TOO_LARGE);

    for (unsigned size : {P2E_NET_MAX_BYTES + 1u, P2E_NET_MAX_BYTES + 2u, 0u}) {
        CHECK(sendRaw(client.value, b, payload.data(), size));
        CHECK(receive(server.value, peer, data.data(), data.size(), length) ==
              (size ? P2E_UDP_TOO_LARGE : P2E_UDP_INVALID));
        CHECK(length == 9999 && same(peer, marker) && data == untouched);
    }
    CHECK(p2e_udp_send(&client.value, &b, payload.data(), P2E_NET_MAX_BYTES) == P2E_UDP_OK);
    CHECK(receive(server.value, peer, data.data(), P2E_NET_MAX_BYTES - 1u, length) == P2E_UDP_SHORT_BUFFER);
    CHECK(length == P2E_NET_MAX_BYTES && same(peer, marker) && data == untouched);
    CHECK(p2e_udp_receive(&server.value, &peer, data.data(), data.size(), &length) == P2E_UDP_WOULD_BLOCK);

    CHECK(p2e_udp_send(&client.value, &b, payload.data(), P2E_NET_MAX_BYTES) == P2E_UDP_OK);
    CHECK(receive(server.value, peer, data.data(), P2E_NET_MAX_BYTES, length) == P2E_UDP_OK);
    CHECK(length == P2E_NET_MAX_BYTES && same(peer, a));
    CHECK(std::memcmp(data.data(), payload.data(), length) == 0 && data[length] == 'x');
    CHECK(p2e_udp_send(&server.value, &peer, data.data(), length) == P2E_UDP_OK);
    CHECK(receive(client.value, peer, data.data(), data.size(), length) == P2E_UDP_OK);
    CHECK(length == P2E_NET_MAX_BYTES && same(peer, b) && std::memcmp(data.data(), payload.data(), length) == 0);

    p2e_udp_close(&server.value);
    p2e_udp_close(&server.value);
    CHECK(p2e_udp_local(&server.value, &peer) == P2E_UDP_INVALID && same(peer, b));
    CHECK(p2e_udp_open(&duplicate.value, &b) == P2E_UDP_OK);
    CHECK(p2e_udp_local(&duplicate.value, &peer) == P2E_UDP_OK && same(peer, b));
    return true;
}
} // namespace

int main()
{
    if (!exercise()) return 1;
    std::puts("PASS IPv4 UDP loopback, endpoint and datagram bounds");
    return 0;
}

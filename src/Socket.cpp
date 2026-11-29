#include "Socket.h"

#include <cstdio>
#include <cstring>

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
    #define NOMINMAX
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    using NativeSocket = SOCKET;
    #define LAST_ERROR WSAGetLastError()
    #define WOULD_BLOCK(e) ((e) == WSAEWOULDBLOCK || (e) == WSAECONNRESET)
#else
    #include <arpa/inet.h>
    #include <fcntl.h>
    #include <netdb.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <unistd.h>
    #include <cerrno>
    using NativeSocket = int;
    #define LAST_ERROR errno
    #define WOULD_BLOCK(e) ((e) == EWOULDBLOCK || (e) == EAGAIN || (e) == ECONNREFUSED)
#endif

static NativeSocket native(intptr_t h) { return static_cast<NativeSocket>(h); }

bool initSockets() {
#ifdef _WIN32
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
#else
    return true;
#endif
}

void shutdownSockets() {
#ifdef _WIN32
    WSACleanup();
#endif
}


std::string Address::toString() const {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u:%u",
                  (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, port);
    return buf;
}

bool Address::resolve(const std::string& host, uint16_t port, Address& out) {
    addrinfo hints{};
    hints.ai_family = AF_INET;       
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* result = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &result) != 0 || !result)
        return false;
    auto* sin = reinterpret_cast<sockaddr_in*>(result->ai_addr);
    out.ip = ntohl(sin->sin_addr.s_addr);
    out.port = port;
    freeaddrinfo(result);
    return true;
}


bool UdpSocket::open(uint16_t port) {
    close();
    auto s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#ifdef _WIN32
    if (s == INVALID_SOCKET) return false;
#else
    if (s < 0) return false;
#endif
    handle_ = static_cast<intptr_t>(s);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY); 
    addr.sin_port = htons(port);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::fprintf(stderr, "bind() to port %u failed (error %d)\n", port, LAST_ERROR);
        close();
        return false;
    }


#ifdef _WIN32
    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    return true;
}

void UdpSocket::close() {
    if (handle_ == kInvalid) return;
#ifdef _WIN32
    closesocket(native(handle_));
#else
    ::close(native(handle_));
#endif
    handle_ = kInvalid;
}

uint16_t UdpSocket::localPort() const {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    if (getsockname(native(handle_),
                    reinterpret_cast<sockaddr*>(&addr), &len) != 0)
        return 0;
    return ntohs(addr.sin_port);
}

bool UdpSocket::send(const Address& to, const void* data, size_t size) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(to.ip);
    addr.sin_port = htons(to.port);
    auto sent = sendto(native(handle_),
                       static_cast<const char*>(data), static_cast<int>(size), 0,
                       reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    return sent == static_cast<decltype(sent)>(size);
}

int UdpSocket::receive(Address& from, void* buffer, size_t capacity) {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    auto n = recvfrom(native(handle_),
                      static_cast<char*>(buffer), static_cast<int>(capacity), 0,
                      reinterpret_cast<sockaddr*>(&addr), &len);
    if (n < 0) {
        int err = LAST_ERROR;

        if (!WOULD_BLOCK(err))
            std::fprintf(stderr, "recvfrom() failed (error %d)\n", err);
        return 0;
    }
    from.ip = ntohl(addr.sin_addr.s_addr);
    from.port = ntohs(addr.sin_port);
    return static_cast<int>(n);
}

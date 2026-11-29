#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

bool initSockets();
void shutdownSockets();

struct Address {
    uint32_t ip   = 0;
    uint16_t port = 0;

    bool operator==(const Address& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Address& o) const { return !(*this == o); }
    std::string toString() const;  

    static bool resolve(const std::string& host, uint16_t port, Address& out);
};

class UdpSocket {
public:
    UdpSocket() = default;
    ~UdpSocket() { close(); }
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    bool open(uint16_t port);  
    void close();
    bool isOpen() const { return handle_ != kInvalid; }
    uint16_t localPort() const;

    bool send(const Address& to, const void* data, size_t size);
    int receive(Address& from, void* buffer, size_t capacity);

private:
    static constexpr intptr_t kInvalid = -1;
    intptr_t handle_ = kInvalid;  
};

#pragma once
#include "Protocol.h"
#include "Socket.h"

#include <random>
#include <string>
#include <vector>

struct NetStats {
    uint32_t packetsSent = 0, packetsReceived = 0;
    float rttMs       = 0;  
    float lossPercent = 0;  
    float kbpsIn = 0, kbpsOut = 0;
};

struct NetSimSettings {
    int   delayMs     = 0;  
    int   jitterMs    = 0;  
    float lossPercent = 0;  
};

class NetSession {
public:
    enum class State { Idle, Hosting, Connecting, Connected, Disconnected };
    enum class Role  { None, Host, Guest };

    bool host(uint16_t port, const std::string& localName, uint8_t scoreToWin);
    bool join(const std::string& hostName, uint16_t port, const std::string& localName);
    void leave();  

    void update(double now);

    void sendHostState(const HostStateMsg& m);
    void sendGuestState(const GuestStateMsg& m);

    bool takeHostState(HostStateMsg& out);
    bool takeGuestState(GuestStateMsg& out);

    State state() const { return state_; }
    Role  role() const { return role_; }
    const std::string& peerName() const { return peerName_; }
    const std::string& statusText() const { return status_; }
    const Address& peerAddress() const { return peer_; }
    uint8_t  scoreToWin() const { return scoreToWin_; }
    uint16_t localPort() const { return socket_.localPort(); }
    const NetStats& stats() const { return stats_; }

    NetSimSettings sim;

private:
    void handlePacket(const Address& from, const uint8_t* data, size_t size);
    void sendPacket(PacketType type, const ByteWriter* payload, bool bypassSim = false);
    void disconnect(const std::string& reason);
    void updateStats();

    struct DelayedPacket {
        double releaseTime;
        std::vector<uint8_t> bytes;
    };

    UdpSocket   socket_;
    State       state_ = State::Idle;
    Role        role_  = Role::None;
    Address     peer_;
    std::string localName_, peerName_, status_;
    uint8_t     scoreToWin_ = 5;

    double now_ = 0, lastReceiveTime_ = 0, lastPingTime_ = 0;
    double lastHelloTime_ = 0, connectStartTime_ = 0;
    uint32_t sequence_ = 0;

    HostStateMsg  hostState_{};
    GuestStateMsg guestState_{};
    uint32_t hostStateSeq_ = 0, guestStateSeq_ = 0;
    bool     hostStateFresh_ = false, guestStateFresh_ = false;

    std::vector<DelayedPacket> delayed_;
    std::mt19937 rng_{std::random_device{}()};

    NetStats stats_;
    double   statsWindowStart_ = 0;
    uint32_t windowBytesIn_ = 0, windowBytesOut_ = 0, windowPacketsIn_ = 0;
    uint32_t highestSeqIn_ = 0, windowStartSeqIn_ = 0;
};

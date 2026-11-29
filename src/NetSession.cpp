#include "NetSession.h"

#include <algorithm>

namespace {
constexpr double kHelloInterval   = 0.25;  
constexpr double kConnectTimeout  = 10.0;  
constexpr double kPingInterval    = 0.5;
constexpr double kTimeout         = 5.0;   
}


bool NetSession::host(uint16_t port, const std::string& localName, uint8_t scoreToWin) {
    leave();
    if (!socket_.open(port)) {
        status_ = "Could not open UDP port " + std::to_string(port) + " (already in use?)";
        state_ = State::Disconnected;
        return false;
    }
    role_ = Role::Host;
    state_ = State::Hosting;
    localName_ = localName;
    scoreToWin_ = scoreToWin;
    status_ = "Waiting for a player on port " + std::to_string(port);
    return true;
}

bool NetSession::join(const std::string& hostName, uint16_t port, const std::string& localName) {
    leave();
    if (!Address::resolve(hostName, port, peer_)) {
        status_ = "Could not resolve address '" + hostName + "'";
        state_ = State::Disconnected;
        return false;
    }
    if (!socket_.open(0)) {  
        status_ = "Could not open a UDP socket";
        state_ = State::Disconnected;
        return false;
    }
    role_ = Role::Guest;
    state_ = State::Connecting;
    localName_ = localName;
    connectStartTime_ = -1;  
    lastHelloTime_ = -1e9;  
    status_ = "Connecting to " + peer_.toString() + " ...";
    return true;
}

void NetSession::leave() {
    if (state_ == State::Connected || state_ == State::Connecting) {
        for (int i = 0; i < 3; ++i) sendPacket(PacketType::Bye, nullptr, true);
    }
    socket_.close();
    delayed_.clear();
    state_ = State::Idle;
    role_ = Role::None;
    peerName_.clear();
    status_.clear();
    hostStateSeq_ = guestStateSeq_ = 0;
    hostStateFresh_ = guestStateFresh_ = false;
    stats_ = {};
    highestSeqIn_ = windowStartSeqIn_ = 0;
}

void NetSession::disconnect(const std::string& reason) {
    socket_.close();
    delayed_.clear();
    state_ = State::Disconnected;
    status_ = reason;
}

void NetSession::update(double now) {
    now_ = now;
    if (!socket_.isOpen()) return;

    uint8_t buffer[kMaxPacketSize];
    Address from;
    int n;
    while (socket_.isOpen() && (n = socket_.receive(from, buffer, sizeof(buffer))) > 0)
        handlePacket(from, buffer, size_t(n));

    if (!socket_.isOpen()) return;  

    for (size_t i = 0; i < delayed_.size();) {
        if (delayed_[i].releaseTime <= now_) {
            socket_.send(peer_, delayed_[i].bytes.data(), delayed_[i].bytes.size());
            delayed_[i] = std::move(delayed_.back());
            delayed_.pop_back();
        } else {
            ++i;
        }
    }

    if (state_ == State::Connecting) {
        if (connectStartTime_ < 0) connectStartTime_ = now_;
        if (now_ - connectStartTime_ > kConnectTimeout) {
            disconnect("No answer from " + peer_.toString());
            return;
        }
        if (now_ - lastHelloTime_ >= kHelloInterval) {
            ByteWriter w;
            w.str(localName_);
            sendPacket(PacketType::Hello, &w);
            lastHelloTime_ = now_;
        }
    } else if (state_ == State::Connected) {
        if (now_ - lastReceiveTime_ > kTimeout) {
            disconnect("Connection timed out");
            return;
        }
        if (now_ - lastPingTime_ >= kPingInterval) {
            ByteWriter w;
            w.u32(uint32_t(now_ * 1000.0));
            sendPacket(PacketType::Ping, &w);
            lastPingTime_ = now_;
        }
    }

    updateStats();
}

void NetSession::handlePacket(const Address& from, const uint8_t* data, size_t size) {
    ByteReader r(data, size);
    uint32_t protocolId = r.u32();
    uint8_t  version    = r.u8();
    auto     type       = PacketType(r.u8());
    uint32_t seq        = r.u32();
    if (!r.ok() || protocolId != kProtocolId || version != kProtocolVersion)
        return;  // not ours

    if (state_ == State::Hosting && type == PacketType::Hello) {
        std::string name = r.str();
        if (!r.ok()) return;
        peer_ = from;
        peerName_ = name.empty() ? "Guest" : name;
        state_ = State::Connected;
        status_ = "Connected to " + peer_.toString();
        lastReceiveTime_ = now_;
    }

    if (from != peer_) return;
    if (state_ != State::Connected && state_ != State::Connecting) return;

    lastReceiveTime_ = now_;
    stats_.packetsReceived++;
    windowPacketsIn_++;
    windowBytesIn_ += uint32_t(size);
    if (highestSeqIn_ == 0) windowStartSeqIn_ = seq - 1;
    highestSeqIn_ = std::max(highestSeqIn_, seq);

    switch (type) {
    case PacketType::Hello: {
        ByteWriter w;
        w.str(localName_);
        w.u8(scoreToWin_);
        sendPacket(PacketType::Welcome, &w);
        break;
    }
    case PacketType::Welcome: {
        if (state_ != State::Connecting) break;
        std::string name = r.str();
        uint8_t toWin = r.u8();
        if (!r.ok()) break;
        peerName_ = name.empty() ? "Host" : name;
        scoreToWin_ = toWin;
        state_ = State::Connected;
        status_ = "Connected to " + peer_.toString();
        break;
    }
    case PacketType::Ping: {
        uint32_t t = r.u32();
        if (!r.ok()) break;
        ByteWriter w;
        w.u32(t);  
        sendPacket(PacketType::Pong, &w);
        break;
    }
    case PacketType::Pong: {
        uint32_t t = r.u32();
        if (!r.ok()) break;
        float sample = float(uint32_t(now_ * 1000.0) - t);
        stats_.rttMs = (stats_.rttMs == 0) ? sample : stats_.rttMs * 0.9f + sample * 0.1f;
        break;
    }
    case PacketType::HostState: {
        HostStateMsg m;
        m.read(r);
        if (r.ok() && seq > hostStateSeq_) {
            hostState_ = m;
            hostStateSeq_ = seq;
            hostStateFresh_ = true;
        }
        break;
    }
    case PacketType::GuestState: {
        GuestStateMsg m;
        m.read(r);
        if (r.ok() && seq > guestStateSeq_) {
            guestState_ = m;
            guestStateSeq_ = seq;
            guestStateFresh_ = true;
        }
        break;
    }
    case PacketType::Bye:
        disconnect(peerName_ + " left the game");
        break;
    }
}

bool NetSession::takeHostState(HostStateMsg& out) {
    if (!hostStateFresh_) return false;
    out = hostState_;
    hostStateFresh_ = false;
    return true;
}

bool NetSession::takeGuestState(GuestStateMsg& out) {
    if (!guestStateFresh_) return false;
    out = guestState_;
    guestStateFresh_ = false;
    return true;
}

void NetSession::sendHostState(const HostStateMsg& m) {
    if (state_ != State::Connected) return;
    ByteWriter w;
    m.write(w);
    sendPacket(PacketType::HostState, &w);
}

void NetSession::sendGuestState(const GuestStateMsg& m) {
    if (state_ != State::Connected) return;
    ByteWriter w;
    m.write(w);
    sendPacket(PacketType::GuestState, &w);
}

void NetSession::sendPacket(PacketType type, const ByteWriter* payload, bool bypassSim) {
    ByteWriter w;
    w.u32(kProtocolId);
    w.u8(kProtocolVersion);
    w.u8(uint8_t(type));
    w.u32(++sequence_);
    if (payload)
        for (size_t i = 0; i < payload->size(); ++i) w.u8(payload->data()[i]);

    stats_.packetsSent++;
    windowBytesOut_ += uint32_t(w.size());

    if (!bypassSim) {
        std::uniform_real_distribution<float> chance(0.0f, 100.0f);
        if (sim.lossPercent > 0 && chance(rng_) < sim.lossPercent)
            return;  
        if (sim.delayMs > 0 || sim.jitterMs > 0) {
            std::uniform_int_distribution<int> jitter(0, std::max(0, sim.jitterMs));
            double delay = (sim.delayMs + jitter(rng_)) / 1000.0;
            delayed_.push_back({now_ + delay, {w.data(), w.data() + w.size()}});
            return;
        }
    }
    socket_.send(peer_, w.data(), w.size());
}

void NetSession::updateStats() {
    double elapsed = now_ - statsWindowStart_;
    if (elapsed < 1.0) return;

    stats_.kbpsIn  = float(windowBytesIn_  * 8 / 1000.0 / elapsed);
    stats_.kbpsOut = float(windowBytesOut_ * 8 / 1000.0 / elapsed);

    uint32_t expected = highestSeqIn_ - windowStartSeqIn_;
    if (expected > 0) {
        float received = float(std::min(windowPacketsIn_, expected));
        stats_.lossPercent = 100.0f * (1.0f - received / float(expected));
    }

    windowStartSeqIn_ = highestSeqIn_;
    windowPacketsIn_ = windowBytesIn_ = windowBytesOut_ = 0;
    statsWindowStart_ = now_;
}

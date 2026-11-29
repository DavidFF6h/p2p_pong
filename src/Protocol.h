#pragma once
#include <cstdint>
#include <cstring>
#include <string>

constexpr uint32_t kProtocolId      = 0x504F4E47;  
constexpr uint8_t  kProtocolVersion = 1;
constexpr size_t   kMaxPacketSize   = 512;
constexpr size_t   kMaxNameLength   = 16;

enum class PacketType : uint8_t {
    Hello = 1,   
    Welcome,     
    Ping,        
    Pong,        
    HostState,   
    GuestState,  
    Bye,         
};

class ByteWriter {
public:
    void u8(uint8_t v) { if (size_ < kMaxPacketSize) data_[size_++] = v; }
    void u16(uint16_t v) { u8(uint8_t(v)); u8(uint8_t(v >> 8)); }
    void u32(uint32_t v) { u16(uint16_t(v)); u16(uint16_t(v >> 16)); }
    void f32(float v) { uint32_t bits; std::memcpy(&bits, &v, 4); u32(bits); }
    void str(const std::string& s) {
        size_t n = s.size() < kMaxNameLength ? s.size() : kMaxNameLength;
        u8(uint8_t(n));
        for (size_t i = 0; i < n; ++i) u8(uint8_t(s[i]));
    }
    const uint8_t* data() const { return data_; }
    size_t size() const { return size_; }

private:
    uint8_t data_[kMaxPacketSize];
    size_t size_ = 0;
};

class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    uint8_t u8() {
        if (pos_ >= size_) { ok_ = false; return 0; }
        return data_[pos_++];
    }
    uint16_t u16() { uint16_t lo = u8(); return uint16_t(lo | (uint16_t(u8()) << 8)); }
    uint32_t u32() { uint32_t lo = u16(); return lo | (uint32_t(u16()) << 16); }
    float f32() { uint32_t bits = u32(); float v; std::memcpy(&v, &bits, 4); return v; }
    std::string str() {
        size_t n = u8();
        if (n > kMaxNameLength) { ok_ = false; return {}; }
        std::string s;
        for (size_t i = 0; i < n; ++i) s += char(u8());
        return s;
    }

    bool ok() const { return ok_; }

private:
    const uint8_t* data_;
    size_t size_, pos_ = 0;
    bool ok_ = true;
};


struct HostStateMsg {
    float   hostPaddleY;
    float   ballX, ballY, ballVX, ballVY;
    uint8_t score0, score1, scoreToWin;
    uint8_t phase;
    float   serveTimer;

    void write(ByteWriter& w) const {
        w.f32(hostPaddleY);
        w.f32(ballX); w.f32(ballY); w.f32(ballVX); w.f32(ballVY);
        w.u8(score0); w.u8(score1); w.u8(scoreToWin);
        w.u8(phase);
        w.f32(serveTimer);
    }
    void read(ByteReader& r) {
        hostPaddleY = r.f32();
        ballX = r.f32(); ballY = r.f32(); ballVX = r.f32(); ballVY = r.f32();
        score0 = r.u8(); score1 = r.u8(); scoreToWin = r.u8();
        phase = r.u8();
        serveTimer = r.f32();
    }
};

struct GuestStateMsg {
    float guestPaddleY;

    void write(ByteWriter& w) const { w.f32(guestPaddleY); }
    void read(ByteReader& r) { guestPaddleY = r.f32(); }
};

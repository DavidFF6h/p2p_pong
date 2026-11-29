#pragma once
#include <cstdint>

namespace pong {

constexpr float kWorldW = 800.0f;
constexpr float kWorldH = 600.0f;

constexpr float kPaddleW      = 12.0f;
constexpr float kPaddleH      = 90.0f;
constexpr float kPaddleMargin = 30.0f;    
constexpr float kPaddleSpeed  = 480.0f;   

constexpr float kBallSize       = 12.0f;
constexpr float kBallStartSpeed = 380.0f;
constexpr float kBallMaxSpeed   = 900.0f;
constexpr float kBallSpeedUp    = 1.06f;  
constexpr float kMaxBounceAngle = 1.05f;  

constexpr float kServeDelay = 1.5f;       
constexpr float kTickDt     = 1.0f / 60.0f;

enum class Phase : uint8_t { Serving, Playing, GameOver };

struct Ball {
    float x, y;    // center
    float vx, vy;  // units per second
};

struct GameState {
    float   paddleY[2];   
    Ball    ball;
    uint8_t score[2];
    uint8_t scoreToWin;
    Phase   phase;
    float   serveTimer;   
    int8_t  serveDir;     
};

struct StepEvents {
    bool paddleHit = false;
    bool wallHit   = false;
    int  scored    = -1;  
};

void  resetMatch(GameState& s, uint8_t scoreToWin);
float paddleX(int side);  

void movePaddle(GameState& s, int side, float input, float dt);

StepEvents stepBall(GameState& s, float dt, bool authoritative);

} 

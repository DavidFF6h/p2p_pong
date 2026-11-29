#include "Game.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace pong {

namespace {

std::mt19937& rng() {
    static std::mt19937 gen{std::random_device{}()};
    return gen;
}

void centerBall(GameState& s) {
    s.ball = {kWorldW * 0.5f, kWorldH * 0.5f, 0.0f, 0.0f};
}

void launchBall(GameState& s) {
    std::uniform_real_distribution<float> angle(-0.4f, 0.4f);
    float a = angle(rng());
    s.ball.vx = std::cos(a) * kBallStartSpeed * s.serveDir;
    s.ball.vy = std::sin(a) * kBallStartSpeed;
}

bool overlaps(float ax, float ay, float aw, float ah,
              float bx, float by, float bw, float bh) {
    return std::abs(ax - bx) * 2.0f < (aw + bw) &&
           std::abs(ay - by) * 2.0f < (ah + bh);
}

} 

float paddleX(int side) {
    return side == 0 ? kPaddleMargin : kWorldW - kPaddleMargin;
}

void resetMatch(GameState& s, uint8_t scoreToWin) {
    s.paddleY[0] = s.paddleY[1] = kWorldH * 0.5f;
    s.score[0] = s.score[1] = 0;
    s.scoreToWin = scoreToWin;
    s.phase = Phase::Serving;
    s.serveTimer = kServeDelay;
    s.serveDir = (rng()() & 1) ? 1 : -1;
    centerBall(s);
}

void movePaddle(GameState& s, int side, float input, float dt) {
    float y = s.paddleY[side] + input * kPaddleSpeed * dt;
    float half = kPaddleH * 0.5f;
    s.paddleY[side] = std::clamp(y, half, kWorldH - half);
}

StepEvents stepBall(GameState& s, float dt, bool authoritative) {
    StepEvents ev;

    if (s.phase == Phase::GameOver) return ev;

    if (s.phase == Phase::Serving) {
        s.serveTimer = std::max(0.0f, s.serveTimer - dt);
        if (authoritative && s.serveTimer <= 0.0f) {
            launchBall(s);
            s.phase = Phase::Playing;
        }
        return ev;
    }

    Ball& b = s.ball;
    b.x += b.vx * dt;
    b.y += b.vy * dt;

    float r = kBallSize * 0.5f;
    if (b.y - r < 0.0f)     { b.y = r;           b.vy =  std::abs(b.vy); ev.wallHit = true; }
    if (b.y + r > kWorldH)  { b.y = kWorldH - r; b.vy = -std::abs(b.vy); ev.wallHit = true; }

    for (int side = 0; side < 2; ++side) {
        bool movingToward = (side == 0) ? b.vx < 0.0f : b.vx > 0.0f;
        if (!movingToward) continue;

        float px = paddleX(side), py = s.paddleY[side];
        if (!overlaps(b.x, b.y, kBallSize, kBallSize, px, py, kPaddleW, kPaddleH))
            continue;

        float offset = (b.y - py) / ((kPaddleH + kBallSize) * 0.5f);
        offset = std::clamp(offset, -1.0f, 1.0f);
        float angle = offset * kMaxBounceAngle;

        float speed = std::sqrt(b.vx * b.vx + b.vy * b.vy);
        speed = std::min(speed * kBallSpeedUp, kBallMaxSpeed);

        float dir = (side == 0) ? 1.0f : -1.0f;
        b.vx = std::cos(angle) * speed * dir;
        b.vy = std::sin(angle) * speed;
        b.x = px + dir * (kPaddleW * 0.5f + r);
        ev.paddleHit = true;
    }

    if (authoritative) {
        int scorer = -1;
        if (b.x < -kBallSize)          scorer = 1;
        if (b.x > kWorldW + kBallSize) scorer = 0;
        if (scorer >= 0) {
            ev.scored = scorer;
            s.score[scorer]++;
            centerBall(s);
            if (s.score[scorer] >= s.scoreToWin) {
                s.phase = Phase::GameOver;
            } else {
                s.phase = Phase::Serving;
                s.serveTimer = kServeDelay;
                s.serveDir = (scorer == 0) ? 1 : -1;  
            }
        }
    }
    return ev;
}

} 

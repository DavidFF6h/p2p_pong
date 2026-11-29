#pragma once

struct Color {
    float r, g, b, a;
};

struct Viewport {
    float x = 0, y = 0, w = 1, h = 1;
};

class Renderer {
public:
    bool init();
    void shutdown();

    void beginFrame(int windowW, int windowH, float fbScale,
                    float worldW, float worldH);

    void rect(float x, float y, float w, float h, Color c);

    void worldToWindow(float wx, float wy, float& outX, float& outY) const;
    const Viewport& viewport() const { return viewport_; }

private:
    unsigned program_ = 0, vao_ = 0, vbo_ = 0;
    int uRect_ = -1, uColor_ = -1, uWorld_ = -1;
    float worldW_ = 1, worldH_ = 1;
    Viewport viewport_;
};

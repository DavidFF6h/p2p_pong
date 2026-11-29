#include "Renderer.h"

#include <glad/gl.h>   
#include <algorithm>
#include <cstdio>

namespace {

const char* kVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aPos;   // unit quad corner, 0..1
uniform vec4 uRect;                  // x, y, w, h in world units
uniform vec2 uWorld;                 // world size
void main() {
    vec2 world = uRect.xy + aPos * uRect.zw;
    // World (0..W, 0..H, y down) -> clip space (-1..1, y up)
    vec2 ndc = vec2(world.x / uWorld.x * 2.0 - 1.0,
                    1.0 - world.y / uWorld.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)";

const char* kFragmentShader = R"(#version 330 core
uniform vec4 uColor;
out vec4 fragColor;
void main() { fragColor = uColor; }
)";

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader compile error:\n%s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

}

bool Renderer::init() {
    GLuint vs = compile(GL_VERTEX_SHADER, kVertexShader);
    GLuint fs = compile(GL_FRAGMENT_SHADER, kFragmentShader);
    if (!vs || !fs) return false;

    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(program_, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader link error:\n%s\n", log);
        return false;
    }
    uRect_  = glGetUniformLocation(program_, "uRect");
    uColor_ = glGetUniformLocation(program_, "uColor");
    uWorld_ = glGetUniformLocation(program_, "uWorld");

    const float quad[] = { 0, 0,  1, 0,  0, 1,  1, 1 };
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glBindVertexArray(0);
    return true;
}

void Renderer::shutdown() {
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);
    vbo_ = vao_ = program_ = 0;
}

void Renderer::beginFrame(int windowW, int windowH, float fbScale,
                          float worldW, float worldH) {
    worldW_ = worldW;
    worldH_ = worldH;

    float scale = std::min(windowW / worldW, windowH / worldH);
    viewport_.w = worldW * scale;
    viewport_.h = worldH * scale;
    viewport_.x = (windowW - viewport_.w) * 0.5f;
    viewport_.y = (windowH - viewport_.h) * 0.5f;

    glViewport(0, 0, int(windowW * fbScale), int(windowH * fbScale));
    glClearColor(0.02f, 0.02f, 0.03f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glViewport(int(viewport_.x * fbScale),
               int((windowH - viewport_.y - viewport_.h) * fbScale),
               int(viewport_.w * fbScale),
               int(viewport_.h * fbScale));

    glUseProgram(program_);
    glUniform2f(uWorld_, worldW, worldH);
    glBindVertexArray(vao_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::rect(float x, float y, float w, float h, Color c) {
    glUniform4f(uRect_, x, y, w, h);
    glUniform4f(uColor_, c.r, c.g, c.b, c.a);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Renderer::worldToWindow(float wx, float wy, float& outX, float& outY) const {
    outX = viewport_.x + wx / worldW_ * viewport_.w;
    outY = viewport_.y + wy / worldH_ * viewport_.h;
}

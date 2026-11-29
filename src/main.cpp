#define GLAD_GL_IMPLEMENTATION
#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include "Game.h"
#include "NetSession.h"
#include "Renderer.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace pong;

namespace {

double nowSeconds() {
    using clock = std::chrono::steady_clock;
    static const auto start = clock::now();
    return std::chrono::duration<double>(clock::now() - start).count();
}

const Color kFieldColor  = {0.07f, 0.08f, 0.11f, 1.0f};
const Color kLineColor   = {1.0f, 1.0f, 1.0f, 0.12f};
const Color kWhite       = {0.92f, 0.93f, 0.96f, 1.0f};
const Color kLocalColor  = {0.33f, 0.78f, 1.0f, 1.0f};
const Color kGhostColor  = {1.0f, 0.35f, 0.35f, 0.45f};

struct App {
    GLFWwindow* window = nullptr;
    Renderer    renderer;
    NetSession  net;

    char name[kMaxNameLength + 1] = "Player";
    char joinAddress[64] = "127.0.0.1";
    int  hostPort = 7777, joinPort = 7777, scoreToWin = 5;

    GameState game{};
    int   localSide = 0;                    
    float remotePaddleTarget = kWorldH * 0.5f;
    float ballOffsetX = 0, ballOffsetY = 0; 
    Ball  serverBall{};                     
    bool  haveServerBall = false;
    bool  wasConnected = false;

    bool showNetPanel = true;
    bool showGhost = false;
    bool escWasDown = false, f1WasDown = false;
};

float readPaddleInput(App& app) {
    if (ImGui::GetIO().WantCaptureKeyboard) return 0.0f;  
    if (!glfwGetWindowAttrib(app.window, GLFW_FOCUSED)) return 0.0f;
    float input = 0.0f;
    if (glfwGetKey(app.window, GLFW_KEY_W) == GLFW_PRESS ||
        glfwGetKey(app.window, GLFW_KEY_UP) == GLFW_PRESS)   input -= 1.0f;
    if (glfwGetKey(app.window, GLFW_KEY_S) == GLFW_PRESS ||
        glfwGetKey(app.window, GLFW_KEY_DOWN) == GLFW_PRESS) input += 1.0f;
    return input;
}

void startMatch(App& app) {
    app.localSide = (app.net.role() == NetSession::Role::Host) ? 0 : 1;
    resetMatch(app.game, app.net.scoreToWin());
    app.remotePaddleTarget = kWorldH * 0.5f;
    app.ballOffsetX = app.ballOffsetY = 0;
    app.haveServerBall = false;
}

void applyHostState(App& app, const HostStateMsg& m) {
    GameState& g = app.game;
    app.remotePaddleTarget = m.hostPaddleY;
    g.score[0] = m.score0;
    g.score[1] = m.score1;
    g.scoreToWin = m.scoreToWin;
    g.phase = Phase(m.phase);
    g.serveTimer = m.serveTimer;
    app.serverBall = {m.ballX, m.ballY, m.ballVX, m.ballVY};
    app.haveServerBall = true;

    GameState future = g;
    future.ball = app.serverBall;
    int steps = int(app.net.stats().rttMs * 0.5f / 1000.0f / kTickDt + 0.5f);
    steps = steps < 0 ? 0 : (steps > 30 ? 30 : steps);
    for (int i = 0; i < steps; ++i) stepBall(future, kTickDt, false);

    float shownX = g.ball.x + app.ballOffsetX;
    float shownY = g.ball.y + app.ballOffsetY;
    g.ball = future.ball;
    app.ballOffsetX = shownX - g.ball.x;
    app.ballOffsetY = shownY - g.ball.y;

    if (g.phase != Phase::Playing || std::hypot(app.ballOffsetX, app.ballOffsetY) > 60.0f)
        app.ballOffsetX = app.ballOffsetY = 0;
}

void fixedUpdate(App& app, float dt) {
    GameState& g = app.game;
    bool isHost = app.net.role() == NetSession::Role::Host;
    int remote = 1 - app.localSide;

    if (isHost) {
        GuestStateMsg m;
        if (app.net.takeGuestState(m)) app.remotePaddleTarget = m.guestPaddleY;
    } else {
        HostStateMsg m;
        if (app.net.takeHostState(m)) applyHostState(app, m);
    }

    movePaddle(g, app.localSide, readPaddleInput(app), dt);
    float follow = 1.0f - std::exp(-25.0f * dt);
    g.paddleY[remote] += (app.remotePaddleTarget - g.paddleY[remote]) * follow;

    stepBall(g, dt, isHost);
    float fade = std::exp(-10.0f * dt);
    app.ballOffsetX *= fade;
    app.ballOffsetY *= fade;

    if (isHost) {
        HostStateMsg m;
        m.hostPaddleY = g.paddleY[0];
        m.ballX = g.ball.x;   m.ballY = g.ball.y;
        m.ballVX = g.ball.vx; m.ballVY = g.ball.vy;
        m.score0 = g.score[0]; m.score1 = g.score[1];
        m.scoreToWin = g.scoreToWin;
        m.phase = uint8_t(g.phase);
        m.serveTimer = g.serveTimer;
        app.net.sendHostState(m);
    } else {
        app.net.sendGuestState({g.paddleY[1]});
    }
}

void drawWorld(App& app) {
    Renderer& r = app.renderer;
    r.rect(0, 0, kWorldW, kWorldH, kFieldColor);
    for (float y = 40; y < kWorldH; y += 30)       
        r.rect(kWorldW * 0.5f - 2, y, 4, 16, kLineColor);

    if (app.net.state() != NetSession::State::Connected) return;
    const GameState& g = app.game;

    for (int side = 0; side < 2; ++side)
        r.rect(paddleX(side) - kPaddleW * 0.5f, g.paddleY[side] - kPaddleH * 0.5f,
               kPaddleW, kPaddleH, side == app.localSide ? kLocalColor : kWhite);

    if (g.phase == Phase::GameOver) return;

    if (app.showGhost && app.haveServerBall && app.localSide == 1)
        r.rect(app.serverBall.x - kBallSize * 0.5f, app.serverBall.y - kBallSize * 0.5f,
               kBallSize, kBallSize, kGhostColor);

    r.rect(g.ball.x + app.ballOffsetX - kBallSize * 0.5f,
           g.ball.y + app.ballOffsetY - kBallSize * 0.5f,
           kBallSize, kBallSize, kWhite);
}

void worldText(App& app, float wx, float wy, float size, ImU32 color, const char* text) {
    float x, y;
    app.renderer.worldToWindow(wx, wy, x, y);
    float scale = app.renderer.viewport().h / kWorldH;  
    ImFont* font = ImGui::GetFont();
    ImVec2 extent = font->CalcTextSizeA(size * scale, FLT_MAX, 0.0f, text);
    ImGui::GetForegroundDrawList()->AddText(
        font, size * scale, ImVec2(x - extent.x * 0.5f, y - extent.y * 0.5f), color, text);
}

void beginCenteredWindow(const char* title) {
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin(title, nullptr,
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
}

void drawMainMenu(App& app) {
    beginCenteredWindow("P2P Pong");
    ImGui::SetNextItemWidth(200);
    ImGui::InputText("Your name", app.name, sizeof(app.name));

    ImGui::SeparatorText("Host a game");
    ImGui::SetNextItemWidth(200);
    ImGui::InputInt("Port##host", &app.hostPort);
    ImGui::SetNextItemWidth(200);
    ImGui::SliderInt("Points to win", &app.scoreToWin, 1, 21);
    if (ImGui::Button("Host", ImVec2(200, 0)))
        app.net.host(uint16_t(app.hostPort), app.name, uint8_t(app.scoreToWin));

    ImGui::SeparatorText("Join a game");
    ImGui::SetNextItemWidth(200);
    ImGui::InputText("Host address", app.joinAddress, sizeof(app.joinAddress));
    ImGui::SetNextItemWidth(200);
    ImGui::InputInt("Port##join", &app.joinPort);
    if (ImGui::Button("Join", ImVec2(200, 0)))
        app.net.join(app.joinAddress, uint16_t(app.joinPort), app.name);

    if (app.net.state() == NetSession::State::Disconnected) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.45f, 1.0f), "%s", app.net.statusText().c_str());
    }
    ImGui::End();
}

void drawWaitingScreen(App& app) {
    beginCenteredWindow("P2P Pong##waiting");
    static const char* dots[] = {"", ".", "..", "..."};
    ImGui::Text("%s%s", app.net.statusText().c_str(), dots[int(ImGui::GetTime() * 3) % 4]);
    if (app.net.role() == NetSession::Role::Host)
        ImGui::TextDisabled("Tell your friend your IP address and port %u.", app.net.localPort());
    if (ImGui::Button("Cancel", ImVec2(120, 0))) app.net.leave();
    ImGui::End();
}

void drawHud(App& app) {
    const GameState& g = app.game;
    bool isHost = app.localSide == 0;
    const char* leftName  = isHost ? app.name : app.net.peerName().c_str();
    const char* rightName = isHost ? app.net.peerName().c_str() : app.name;
    const ImU32 dim = IM_COL32(255, 255, 255, 110), bright = IM_COL32(235, 238, 245, 255);

    char buf[64];
    std::snprintf(buf, sizeof(buf), "%d", g.score[0]);
    worldText(app, kWorldW * 0.25f, 60, 64, bright, buf);
    std::snprintf(buf, sizeof(buf), "%d", g.score[1]);
    worldText(app, kWorldW * 0.75f, 60, 64, bright, buf);
    worldText(app, kWorldW * 0.25f, 105, 18, dim, leftName);
    worldText(app, kWorldW * 0.75f, 105, 18, dim, rightName);

    if (g.phase == Phase::Serving) {
        std::snprintf(buf, sizeof(buf), "%.0f", std::ceil(g.serveTimer));
        worldText(app, kWorldW * 0.5f, kWorldH * 0.5f - 60, 40, bright, buf);
    }
    worldText(app, kWorldW * 0.5f, 18, 13, dim, "W/S or arrows   F1: network   Esc: leave");

    if (g.phase == Phase::GameOver) {
        beginCenteredWindow("Game over");
        bool hostWon = g.score[0] > g.score[1];
        ImGui::Text("%s wins %d - %d!", hostWon ? leftName : rightName,
                    std::max(g.score[0], g.score[1]), std::min(g.score[0], g.score[1]));
        if (isHost) {
            if (ImGui::Button("Rematch", ImVec2(120, 0))) resetMatch(app.game, g.scoreToWin);
            ImGui::SameLine();
        } else {
            ImGui::TextDisabled("Waiting for the host to start a rematch");
        }
        if (ImGui::Button("Leave", ImVec2(120, 0))) app.net.leave();
        ImGui::End();
    }
}

void drawNetPanel(App& app) {
    if (!app.showNetPanel) return;
    ImVec2 corner(10, ImGui::GetIO().DisplaySize.y - 10);
    ImGui::SetNextWindowPos(corner, ImGuiCond_Always, ImVec2(0, 1));
    ImGui::SetNextWindowBgAlpha(0.5f);
    if (!ImGui::Begin("Network", &app.showNetPanel, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    const NetSession& net = app.net;
    const NetStats& s = net.stats();
    const char* states[] = {"Idle", "Hosting", "Connecting", "Connected", "Disconnected"};
    ImGui::Text("State:      %s", states[int(net.state())]);
    if (net.state() == NetSession::State::Connected) {
        ImGui::Text("Role:       %s", net.role() == NetSession::Role::Host ? "Host (ball authority)" : "Guest");
        ImGui::Text("Peer:       %s (%s)", net.peerName().c_str(), net.peerAddress().toString().c_str());
        ImGui::Text("Ping:       %.0f ms", s.rttMs);
        ImGui::Text("Loss in:    %.1f %%", s.lossPercent);
        ImGui::Text("Traffic:    %.1f kbit/s in, %.1f kbit/s out", s.kbpsIn, s.kbpsOut);
        ImGui::Text("Packets:    %u sent, %u received", s.packetsSent, s.packetsReceived);
    }

    ImGui::SeparatorText("Network simulator (outgoing)");
    ImGui::SetNextItemWidth(180);
    ImGui::SliderInt("Delay (ms)", &app.net.sim.delayMs, 0, 500);
    ImGui::SetNextItemWidth(180);
    ImGui::SliderInt("Jitter (ms)", &app.net.sim.jitterMs, 0, 200);
    ImGui::SetNextItemWidth(180);
    ImGui::SliderFloat("Loss (%)", &app.net.sim.lossPercent, 0.0f, 50.0f, "%.0f");
    if (app.localSide == 1)
        ImGui::Checkbox("Show host's ball (red ghost)", &app.showGhost);
    ImGui::End();
}

void handleHotkeys(App& app) {
    bool esc = glfwGetKey(app.window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    bool f1  = glfwGetKey(app.window, GLFW_KEY_F1) == GLFW_PRESS;
    if (esc && !app.escWasDown && app.net.state() == NetSession::State::Connected)
        app.net.leave();
    if (f1 && !app.f1WasDown) app.showNetPanel = !app.showNetPanel;
    app.escWasDown = esc;
    app.f1WasDown = f1;
}

void parseArgs(App& app, int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        bool hasValue = i + 1 < argc;
        if (arg == "--name" && hasValue) {
            std::snprintf(app.name, sizeof(app.name), "%s", argv[++i]);
        } else if (arg == "--host") {
            if (hasValue && argv[i + 1][0] != '-') app.hostPort = std::atoi(argv[++i]);
            app.net.host(uint16_t(app.hostPort), app.name, uint8_t(app.scoreToWin));
        } else if (arg == "--join" && hasValue) {
            std::string target = argv[++i];
            size_t colon = target.rfind(':');
            if (colon != std::string::npos) {
                app.joinPort = std::atoi(target.c_str() + colon + 1);
                target = target.substr(0, colon);
            }
            std::snprintf(app.joinAddress, sizeof(app.joinAddress), "%s", target.c_str());
            app.net.join(app.joinAddress, uint16_t(app.joinPort), app.name);
        }
    }
}

} 

int main(int argc, char** argv) {
    if (!initSockets()) { std::fprintf(stderr, "Could not start networking\n"); return 1; }
    if (!glfwInit())    { std::fprintf(stderr, "Could not start GLFW\n"); return 1; }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);

    App app;
    app.window = glfwCreateWindow(1024, 768, "P2P Pong", nullptr, nullptr);
    if (!app.window) { std::fprintf(stderr, "Could not create an OpenGL 3.3 window\n"); return 1; }
    glfwMakeContextCurrent(app.window);
    glfwSwapInterval(1);  

    if (!gladLoadGL(glfwGetProcAddress)) { std::fprintf(stderr, "Could not load OpenGL\n"); return 1; }
    std::printf("OpenGL %s\n", reinterpret_cast<const char*>(glGetString(GL_VERSION)));

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;  
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(app.window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    if (!app.renderer.init()) return 1;
    parseArgs(app, argc, argv);

    double previous = nowSeconds(), accumulator = 0.0;

    while (!glfwWindowShouldClose(app.window)) {
        glfwPollEvents();
        double now = nowSeconds();
        double frameTime = std::min(now - previous, 0.25);  
        previous = now;

        app.net.update(now);
        bool connected = app.net.state() == NetSession::State::Connected;
        if (connected && !app.wasConnected) startMatch(app);
        app.wasConnected = connected;

        if (connected) {
            accumulator += frameTime;
            while (accumulator >= kTickDt) {
                fixedUpdate(app, kTickDt);
                accumulator -= kTickDt;
            }
        } else {
            accumulator = 0.0;
        }
        handleHotkeys(app);

        int winW, winH, fbW, fbH;
        glfwGetWindowSize(app.window, &winW, &winH);
        glfwGetFramebufferSize(app.window, &fbW, &fbH);
        if (winW > 0 && winH > 0) {
            app.renderer.beginFrame(winW, winH, float(fbW) / float(winW), kWorldW, kWorldH);
            drawWorld(app);
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        switch (app.net.state()) {
        case NetSession::State::Idle:
        case NetSession::State::Disconnected: drawMainMenu(app);      break;
        case NetSession::State::Hosting:
        case NetSession::State::Connecting:   drawWaitingScreen(app); break;
        case NetSession::State::Connected:    drawHud(app);           break;
        }
        drawNetPanel(app);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(app.window);
    }

    app.net.leave();
    app.renderer.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(app.window);
    glfwTerminate();
    shutdownSockets();
    return 0;
}

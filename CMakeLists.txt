cmake_minimum_required(VERSION 3.20)
project(P2PPong LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# --- GLFW: window, OpenGL context, keyboard input -------------------------
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
    GIT_SHALLOW    TRUE)

# --- Dear ImGui: immediate-mode UI (has no CMakeLists, we build it below) --
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.93.1
    GIT_SHALLOW    TRUE)

FetchContent_MakeAvailable(glfw imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

# --- The game ---------------------------------------------------------------
find_package(OpenGL REQUIRED)

add_executable(p2p_pong
    src/main.cpp
    src/Renderer.cpp
    src/Game.cpp
    src/Socket.cpp
    src/NetSession.cpp)

# GLFW ships a ready-made glad OpenGL loader in deps/glad/gl.h
target_include_directories(p2p_pong PRIVATE ${glfw_SOURCE_DIR}/deps)
target_link_libraries(p2p_pong PRIVATE imgui glfw OpenGL::GL)

if(WIN32)
    target_link_libraries(p2p_pong PRIVATE ws2_32)   # Winsock
endif()

if(MSVC)
    target_compile_options(p2p_pong PRIVATE /W4)
else()
    target_compile_options(p2p_pong PRIVATE -Wall -Wextra)
endif()

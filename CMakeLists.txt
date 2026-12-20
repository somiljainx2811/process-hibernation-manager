# Process Hibernation Manager - freeze idle apps with cgroup v2 and push their
# memory out to swap. A GPU-rendered, immediate-mode desktop application:
#
#   GLFW window  ->  wgpu-native (Vulkan)  ->  custom UI renderer
#
# Everything is fetched automatically on first configure (GLFW, wgpu-native,
# stb, nlohmann/json), so a build is:
#
#   cmake -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build
#   ./build/process-hibernation-manager
#
# Offline / pinned setups: point PHM_DEPS_DIR at a folder that already
# contains wgpu/ (include + lib), stb/ and json/.
#
# No fonts are bundled. Text uses fonts found in the system font directories
# (and falls back to a built-in bitmap font); see the README.

cmake_minimum_required(VERSION 3.20)
project(process-hibernation-manager VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(PHM_DEPS_DIR "" CACHE PATH "Optional folder with pre-downloaded wgpu/, stb/, json/ (offline builds)")
set(PHM_WGPU_VERSION "v25.0.2.2" CACHE STRING "wgpu-native release the sources were written against")

# The backend reads /proc and writes cgroup v2 files, so it is Linux-only.
if(NOT (CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    message(FATAL_ERROR "Process Hibernation Manager requires Linux (cgroup v2).")
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# --- GLFW ---------------------------------------------------------------
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
# X11 covers native X11 and XWayland. Flip on for a native Wayland surface
# (needs wayland-scanner / wayland-protocols).
option(PHM_GLFW_WAYLAND "Build GLFW's native Wayland backend" OFF)
set(GLFW_BUILD_WAYLAND ${PHM_GLFW_WAYLAND} CACHE BOOL "" FORCE)
set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(glfw)

# --- wgpu-native (precompiled) ---------------------------------------------
if(PHM_DEPS_DIR AND EXISTS "${PHM_DEPS_DIR}/wgpu/include")
    set(WGPU_ROOT "${PHM_DEPS_DIR}/wgpu")
else()
    FetchContent_Declare(wgpu_native
        URL "https://github.com/gfx-rs/wgpu-native/releases/download/${PHM_WGPU_VERSION}/wgpu-linux-x86_64-release.zip")
    FetchContent_MakeAvailable(wgpu_native)
    set(WGPU_ROOT "${wgpu_native_SOURCE_DIR}")
endif()
set(WGPU_INCLUDE_DIR "${WGPU_ROOT}/include/webgpu")
set(WGPU_LIB_DIR "${WGPU_ROOT}/lib")

# --- stb (header-only; implementations live in src/ui/ui_renderer.cpp) -----
if(PHM_DEPS_DIR AND EXISTS "${PHM_DEPS_DIR}/stb/stb_image.h")
    set(STB_DIR "${PHM_DEPS_DIR}/stb")
else()
    FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git
        GIT_TAG 21866938dc8288aec83f31bb02e655a0d3847cd7 GIT_SHALLOW FALSE)
    FetchContent_GetProperties(stb)
    if(NOT stb_POPULATED)
        FetchContent_Populate(stb)
    endif()
    set(STB_DIR "${stb_SOURCE_DIR}")
endif()

# --- nlohmann/json ------------------------------------------------------------
if(PHM_DEPS_DIR AND EXISTS "${PHM_DEPS_DIR}/json/include/nlohmann/json.hpp")
    add_library(phm_json INTERFACE)
    target_include_directories(phm_json INTERFACE "${PHM_DEPS_DIR}/json/include")
else()
    set(JSON_BuildTests OFF CACHE INTERNAL "")
    FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
    FetchContent_MakeAvailable(json)
    add_library(phm_json INTERFACE)
    target_link_libraries(phm_json INTERFACE nlohmann_json::nlohmann_json)
endif()

find_package(Threads REQUIRED)
add_executable(process-hibernation-manager
    src/main.cpp src/window/window.cpp src/gpu/gpu_context.cpp src/ui/ui_renderer.cpp)
target_include_directories(process-hibernation-manager PRIVATE src "${WGPU_INCLUDE_DIR}" "${STB_DIR}")
target_compile_definitions(process-hibernation-manager PRIVATE GLFW_INCLUDE_NONE)
target_link_libraries(process-hibernation-manager PRIVATE
    glfw phm_json Threads::Threads "${WGPU_LIB_DIR}/libwgpu_native.a" ${CMAKE_DL_LIBS} m X11)

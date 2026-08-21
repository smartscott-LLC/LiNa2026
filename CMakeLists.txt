cmake_minimum_required(VERSION 3.24 FATAL_ERROR)
project(LiNa_Core VERSION 1.0.0 LANGUAGES CXX C)

# ============================================================================
# LINA ARCHITECTURE — BUILD CONFIGURATION
# Localized Deployment: Kansas City, Missouri Data Center Topology
# Hardware Acceleration: AVX-512 (CPU) — CUDA optional for edge nodes
# ============================================================================

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Default to Release
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

# Compiler warnings — scoped to our targets later, not global
set(LINA_WARNING_FLAGS -Wall -Wextra -pedantic)
if(MSVC)
    set(LINA_WARNING_FLAGS /W4 /WX /Ot /Oi /EHsc)
else()
    add_compile_options(-O3 -march=native -pthread)
endif()

# Ensure /usr/local cmake configs are discoverable (redis-plus-plus installs here)
list(APPEND CMAKE_PREFIX_PATH "/usr/local")
# Our cmake/ modules (hiredisConfig stub for redis++ find_dependency)
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# ============================================================================
# SECTION 1: System Dependencies
# ============================================================================

# Eigen3 — 14D ethical polytope linear algebra
find_package(Eigen3 3.3 REQUIRED NO_MODULE)

# hiredis — found via pkg-config (apt libhiredis-dev has no cmake config)
find_package(PkgConfig REQUIRED)
pkg_check_modules(HIREDIS REQUIRED IMPORTED_TARGET hiredis)

# redis-plus-plus — Dragonfly volatile cache connector
find_package(redis++ REQUIRED)

# libpqxx — found via pkg-config (apt libpqxx-dev has no cmake config)
pkg_check_modules(PQXX REQUIRED IMPORTED_TARGET libpqxx)

# PostgreSQL C headers
find_package(PostgreSQL REQUIRED)

# libcurl + nlohmann_json — hybrid LLM cloud-fallback
find_package(CURL REQUIRED)
find_package(nlohmann_json REQUIRED)

# GLFW3 + OpenGL — Obsidian Command Center render pipeline
find_package(glfw3 REQUIRED)
find_package(OpenGL REQUIRED)

# Threads
find_package(Threads REQUIRED)

# ============================================================================
# SECTION 2: FetchContent — Dear ImGui
# ============================================================================
include(FetchContent)

# Dear ImGui — immediate-mode GUI for Obsidian Command Center
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.8
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(imgui)

# ============================================================================
# SECTION 3: Dear ImGui sources (compiled as part of our target)
# ============================================================================
set(IMGUI_DIR ${imgui_SOURCE_DIR})
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

# ============================================================================
# SECTION 4: Target Definitions
# ============================================================================
add_executable(lina_core)

target_sources(lina_core PRIVATE
    main.cpp
    src/value_engine.cpp
    src/lina_core.cpp
    src/memory_substrate.cpp
    src/inference_engine.cpp
    src/command_center.cpp
    src/dragoncache.cpp
    src/tool_engine.cpp
    src/browser_driver.cpp
    src/continuous_turn.cpp
    ${IMGUI_SOURCES}
)

target_include_directories(lina_core PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    /home/server/llama.cpp/include
    /home/server/llama.cpp/ggml/include
    /home/server/llama.cpp/common
)

# Apply warnings only to our code, not third-party headers
target_compile_options(lina_core PRIVATE ${LINA_WARNING_FLAGS})

# RPATH so the binary finds llama.cpp shared libs at runtime
set_target_properties(lina_core PROPERTIES
    BUILD_RPATH "/home/server/llama.cpp/build/bin"
    INSTALL_RPATH "/home/server/llama.cpp/build/bin"
)

target_link_libraries(lina_core PRIVATE
    # Linear algebra
    Eigen3::Eigen
    # Volatile cache (Dragonfly via Redis protocol)
    redis++::redis++
    PkgConfig::HIREDIS
    # Permanent semantic memory
    PkgConfig::PQXX
    ${PostgreSQL_LIBRARIES}
    # Cloud LLM fallback
    CURL::libcurl
    nlohmann_json::nlohmann_json
    # UI pipeline
    glfw
    OpenGL::GL
    # Bare-metal inference (local build at /home/server/llama.cpp)
    /home/server/llama.cpp/build/bin/libllama.so
    /home/server/llama.cpp/build/bin/libggml.so
    /home/server/llama.cpp/build/bin/libggml-base.so
    /home/server/llama.cpp/build/bin/libggml-cpu.so
    # System
    Threads::Threads
    z  # zlib — SurgicalWeave context compression
)

# ============================================================================
# SECTION 5: Build Definitions
# ============================================================================
target_compile_definitions(lina_core PRIVATE
    LINA_DEPLOYMENT_NODE="Kansas_City_MO"
    LINA_IDENTITY_MARKER="Point_C_Acceptable"
    LINA_ETHICAL_SPACE_DIM=14
)

# ============================================================================
# SECTION 6: DragonCache Carve Tool (separate executable)
# ============================================================================
add_executable(dragoncache_carve
    scripts/dragoncache_carve.cpp
)
target_include_directories(dragoncache_carve PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ============================================================================
# SECTION 7: Install
# ============================================================================
install(TARGETS lina_core
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

message(STATUS "============================================================")
message(STATUS "LiNa Core Framework — build configuration loaded.")
message(STATUS "Target: lina_core | C++17 | Deployment: Kansas_City_MO")
message(STATUS "============================================================")

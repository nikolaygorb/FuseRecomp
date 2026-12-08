# fuserecomp - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(fuserecomp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Fix git symlinks on Windows (libmspack in SDK uses symlinks)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/fix_symlinks.cmake)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/build_optimizations.cmake)

# Build ReXGlue SDK from source (git submodule)
set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rexglue-sdk" CACHE PATH "Path to rexglue-sdk source tree" FORCE)

# Enable both graphics backends
if(WIN32)
    set(REXGLUE_USE_D3D12 ON CACHE BOOL "Enable D3D12 graphics backend")
    set(REXGLUE_USE_D3D11 ON CACHE BOOL "Enable D3D11 graphics backend [experimental]")
endif()
set(REXGLUE_USE_VULKAN ON CACHE BOOL "Enable Vulkan graphics backend")

include(generated/rexglue.cmake)

# Sources
set(FUSERECOMP_SOURCES
    src/main.cpp
    src/game_cvars.cpp
    src/game_patches.cpp
    src/fuse_hooks.cpp
    src/gpu_wait_hook.cpp
    src/game_timing.cpp
    src/native_memory_hook.cpp
    src/language_hook.cpp
    src/fov/fov_hook.cpp
    src/fov/fov_settings.cpp
    src/mouse/mouse_look.cpp
    src/mouse/mouse_look_hook.cpp
    src/render/engine/engine.cpp
    src/render/engine/scene_probe.cpp
    src/render/engine/render_hooks.cpp
    src/render/engine/d3d/draw_plan.cpp
    src/render/engine/d3d/draw_verify.cpp
    src/render/engine/d3d/draw_census.cpp
    src/render/engine/d3d/draw_bridge.cpp
)

if(WIN32)
    list(APPEND FUSERECOMP_SOURCES
        src/fuserecomp.rc
    )
endif()

if(WIN32)
    add_executable(fuserecomp WIN32 ${FUSERECOMP_SOURCES})
else()
    add_executable(fuserecomp ${FUSERECOMP_SOURCES})
endif()

# GPU_PLUGINS xenos required for xenos rendering; without it rexgpu-xenosd.dll
# isn't staged next to the exe and the runtime fails to find the GPU plugin.
rexglue_setup_target(fuserecomp GPU_PLUGINS xenos native)

# The runtime and plugins next to the exe also when only they were rebuilt
# (the native plugin carries the scene consumer, upscalers and frame generation).
add_custom_target(fuse_stage_runtime
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:rexruntime> $<TARGET_FILE:rexgpu-native> $<TARGET_FILE:rexgpu-xenos>
            $<TARGET_FILE_DIR:fuserecomp>
    DEPENDS rexruntime rexgpu-native rexgpu-xenos
    VERBATIM)
add_dependencies(fuserecomp fuse_stage_runtime)

rexglue_add_launcher(fuserecomp ICON_RC src/fuserecomp.rc)

# SDL looks for this file (name set by settings/mapping.toml's
# hid_mappings_file) next to the exe at startup to fill in gamepads it
# doesn't already recognize. Sourced from
# https://github.com/mdqinc/SDL_GameControllerDB, see settings/README.md.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/settings/gamecontrollerdb.txt")
    add_custom_command(TARGET fuserecomp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/settings/gamecontrollerdb.txt"
                "$<TARGET_FILE_DIR:fuserecomp>/gamecontrollerdb.txt"
        COMMENT "Copying gamecontrollerdb.txt next to fuserecomp.exe")
endif()

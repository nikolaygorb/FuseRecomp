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

# PC SETTINGS / EXIT GAME in the game's menus (src/settings/settings.h).
set(FUSERECOMP_SETTINGS_SOURCES
    src/settings/settings.cpp
    src/settings/capabilities.cpp
    src/settings/catalog.cpp
    src/settings/session.cpp
    src/settings/persistence.cpp
    src/settings/config_transaction.cpp
    src/settings/compare/comparison.cpp
    src/settings/compare/controls.cpp
    src/settings/compare/fonts.cpp
    src/settings/compare/option.cpp
    src/settings/compare/painter.cpp
    src/settings/compare/picture.cpp
    src/settings/compare/preview.cpp
    src/settings/compare/screen.cpp
    src/settings/compare/settling.cpp
    src/settings/compare/upscaler.cpp
    src/settings/compare/viewer.cpp
    src/settings/input/capture.cpp
    src/settings/input/system.cpp
    src/settings/scaleform/commands.cpp
    src/settings/scaleform/movie_patch.cpp
    src/settings/scaleform/movie_file_hook.cpp
    src/settings/scaleform/external_interface_hook.cpp
    # The launcher's rows and settings files; the Launcher executable is unchanged.
    ${REXSDK_DIR}/src/launcher/launcher_manifest.cpp
    ${REXSDK_DIR}/src/launcher/launcher_bindings.cpp
    ${REXSDK_DIR}/src/launcher/launcher_settings.cpp)

# Sources
set(FUSERECOMP_SOURCES
    src/main.cpp
    src/game_cvars.cpp
    src/game_patches.cpp
    src/fuse_hooks.cpp
    src/gpu_wait_hook.cpp
    src/poll_pause_hook.cpp
    src/game_timing.cpp
    src/native_memory_hook.cpp
    src/language_hook.cpp
    src/aspect/aspect_ratio.cpp
    src/fov/fov_hook.cpp
    src/fov/fov_settings.cpp
    src/mouse/mouse_look.cpp
    src/mouse/mouse_look_hook.cpp
    src/mouse/menu_pointer.cpp
    ${FUSERECOMP_SETTINGS_SOURCES}
    src/render/engine/engine.cpp
    src/render/engine/scene_probe.cpp
    src/render/engine/render_hooks.cpp
    src/render/shader_prepare_hooks.cpp
    src/render/engine/d3d/draw_plan.cpp
    src/render/engine/d3d/draw_verify.cpp
    src/render/engine/d3d/draw_census.cpp
    src/render/engine/d3d/draw_bridge.cpp
)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    list(APPEND FUSERECOMP_SOURCES
        src/render/engine/occlusion/occlusion_hook.cpp
        src/render/engine/occlusion/occlusion_kernel.cpp
        src/render/engine/occlusion/occlusion_verify.cpp
    )
endif()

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
# launcher/launcher_settings.h and its siblings (src/settings), and renderdoc_app.h that
# rex/ui/vulkan/device.h pulls in (src/settings/capabilities.cpp: upscaler support).
target_include_directories(fuserecomp PRIVATE
    "${REXSDK_DIR}/src"
    "${REXSDK_DIR}/thirdparty/renderdoc")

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

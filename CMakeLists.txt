# rbb - Rock Band Blitz (Xbox 360), recompiled with the ReXGlue SDK and drawn by NativeXRenderer.
#
# Laid out like Rock Band 2's RB2Recomp (MIT, Gustavo Garcia), which integrates the same pieces:
#   thirdparty/rexglue-sdk   ElGuslml/rexglue-sdk, branch recomp (the SDK changes NativeXRenderer needs),
#                            with patches/rexglue-sdk-rbb.patch (the 32-bit UNORM texture load)
#   native_x_renderer        ElGuslml/NativeXRenderer, with patches/native-x-renderer-rbb.patch
# tools/build.ps1 fetches both at the commits this project was written against and applies the patches.
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(rbb LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The SDK's own CPU baseline (x86-64-v2: SSE4.2 and POPCNT).
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    add_compile_options(-march=x86-64-v2)
endif()

set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rexglue-sdk" CACHE PATH "Path to the rexglue-sdk source tree")
if(NOT EXISTS "${REXSDK_DIR}/RECOMP.md")
    message(FATAL_ERROR
        "The ReXGlue SDK (${REXSDK_DIR}) is missing or not ElGuslml's recomp branch. Run tools/build.ps1 (tools/build-linux.sh on Linux).")
endif()

# Vulkan only.
set(REXGLUE_USE_D3D12 OFF CACHE BOOL "Enable the D3D12 graphics backend" FORCE)
set(REXGLUE_USE_VULKAN ON CACHE BOOL "Enable the Vulkan graphics backend" FORCE)

include(generated/rexglue.cmake)

# The first build of a fresh tree runs the codegen, which writes generated/default/sources.cmake; CMake then
# configures again to pick the generated sources up (RB2Recomp's marker file, same reasoning).
set(RBB_CODEGEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/generated/default")
set(RBB_SOURCES_MARKER "${RBB_CODEGEN_DIR}/sources.cmake.configured")
if(EXISTS "${RBB_CODEGEN_DIR}/sources.cmake")
    file(COPY_FILE "${RBB_CODEGEN_DIR}/sources.cmake" "${RBB_SOURCES_MARKER}" ONLY_IF_DIFFERENT)
elseif(NOT EXISTS "${RBB_SOURCES_MARKER}")
    file(WRITE "${RBB_SOURCES_MARKER}" "")
endif()
add_custom_command(
    OUTPUT "${RBB_SOURCES_MARKER}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${RBB_CODEGEN_DIR}/sources.cmake" "${RBB_SOURCES_MARKER}"
    DEPENDS "${RBB_CODEGEN_DIR}/codegen.build.stamp"
    COMMENT "Checking the list of generated sources"
    VERBATIM)
add_custom_target(rbb_sources_marker DEPENDS "${RBB_SOURCES_MARKER}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${RBB_SOURCES_MARKER}")

set(RBB_SOURCES
    src/main.cpp
    src/native_x_renderer_rbb.cpp   # NativeXRenderer: the D3D hooks and the device layout
    src/rbb_mogg_keys.cpp           # song audio keys
    src/options.cpp                 # Rock Band Blitz Launcher's options, the frame rate, user data and profiles
    src/widescreen.cpp              # ultrawide: the game's cameras widened to the window (Hor+)
    src/glyphs.cpp                  # the button glyphs in the game (rbb_glyphs; glyphs/ next to the game)
    src/hitch_report.cpp            # the hitch report: where a long frame's time goes (rbb_hitch_report)
    src/song_lookup.cpp             # the song list's lookup by id without a list walk (rbb_fast_song_lookup)
    src/menu_logo.cpp               # the main menu's logo (rbb_menu_logo; logo/ next to the game)
    src/milo_assets.cpp             # the installed game's archive and textures, read for both
    src/quit_prompt.cpp             # "Quit the game?" with B on the main menu
    src/mods.cpp                    # the launcher's Mods tab: no dirty disk error, Blitz Ultimate's patch archive
    src/crash_handler.cpp           # a crash's place and call stack in the log, and a minidump
    src/package_install.cpp         # the launcher's first run: the game from the player's Xbox Live Arcade package
    src/rbb_diag_stream.cpp         # song-stream diagnostics, only active with RBB_DIAG_STREAM=1
    src/rbb_diag_tex.cpp            # highway table diagnostics, only active with RBB_DIAG_TEX=1
)

if(WIN32)
    add_executable(rbb WIN32 ${RBB_SOURCES})
else()
    add_executable(rbb ${RBB_SOURCES})
endif()

rexglue_setup_target(rbb GPU_PLUGINS xenos)
add_dependencies(rbb rbb_sources_marker)

# NativeXRenderer.
add_subdirectory(native_x_renderer)
target_link_libraries(rbb PRIVATE native_x_renderer)
native_x_renderer_copy_runtime(rbb)   # NVIDIA's DLSS runtime next to the executable

# rex_app.h needs Dear ImGui's headers when the SDK is built from source (the symbols come from rexruntime).
target_include_directories(rbb PRIVATE "${REXSDK_DIR}/thirdparty/imgui" src res
                           "${REXSDK_DIR}/thirdparty/stb" "${REXSDK_DIR}/thirdparty/xxHash")

# Crash reports (src/crash_handler.cpp): dbghelp for the minidump, and the linker's map next to rbb.exe (rbb on
# Linux), from which the report names the recompiled game's functions (sub_<guest address>).
if(WIN32)
    target_link_libraries(rbb PRIVATE dbghelp)
    target_link_options(rbb PRIVATE "LINKER:/MAP:$<TARGET_FILE_DIR:rbb>/rbb.map")
else()
    # Linux: the SDK's shared libraries (librexruntime.so, the GPU plugin) and the build container's C++ library
    # (tools/build-linux.sh copies libstdc++.so.6 and libgcc_s.so.1: SteamOS's may be older) next to rbb, found from
    # there wherever the folder is copied. DT_RPATH, which the shared libraries' own dependencies follow too.
    set_target_properties(rbb PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
    target_link_options(rbb PRIVATE "LINKER:--disable-new-dtags")
    # The SDK stages its shared runtime next to the game on Windows (and macOS) only: here too, so that the build
    # folder runs as it is.
    foreach(runtime_library rex::runtime rexruntime rex::TracyClient TracyClient)
        if(TARGET ${runtime_library})
            get_target_property(runtime_type ${runtime_library} TYPE)
            if(runtime_type STREQUAL "SHARED_LIBRARY")
                add_custom_command(TARGET rbb POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:${runtime_library}> $<TARGET_FILE_DIR:rbb>
                    VERBATIM)
            endif()
        endif()
    endforeach()
    # The crash report's names (src/crash_handler.cpp): ld.lld's map next to rbb.
    target_link_options(rbb PRIVATE -fuse-ld=lld "LINKER:-Map=$<TARGET_FILE_DIR:rbb>/rbb.map")
endif()

# The button glyphs (glyphs/: one folder of pictures a controller), next to the game and the launcher: the launcher's
# hints draw them, and the game draws its prompts with them (src/glyphs.cpp, rbb_glyphs). And the Recompiled logo's
# plate (logo/, src/menu_logo.cpp, rbb_menu_logo).
add_custom_command(TARGET rbb POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/glyphs" "$<TARGET_FILE_DIR:rbb>/glyphs"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/logo" "$<TARGET_FILE_DIR:rbb>/logo"
    VERBATIM)

# The public package (tools/build.ps1 -Public): no game data of any kind in the executables. Without this machine's
# game folder (the player puts their own copy in assets\\ next to rbb.exe) and without the song audio keys built in
# (a player's own mogg_keys.txt next to rbb.exe, if any). The icon is the project's own and stays.
option(RBB_PUBLIC "Build the shareable package: no game data or keys built in" OFF)
get_filename_component(RBB_GAME_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
if(RBB_PUBLIC)
    target_compile_definitions(rbb PRIVATE RBB_PUBLIC=1)
else()
    # Game files: the folder this project sits in, unless assets\ next to rbb.exe or --game_data_root says otherwise.
    target_compile_definitions(rbb PRIVATE RBB_DEFAULT_GAME_ROOT="${RBB_GAME_ROOT}")
endif()

# Rock Band Blitz Launcher (ElGuslml/RecompLauncher, fetched by tools/build.ps1 into recomp_launcher/): graphics
# settings, the frame rate, the image format (ultrawide), controls and the DLC folder, written to rbb_options.toml
# next to rbb.exe, which reads it at start (src/options.cpp). Its Play button starts rbb.exe. The game's own profile
# is launcher/game.h, game.cpp, palette.h and art/; its resources res/launcher.rc.
set(RECOMP_LAUNCHER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/recomp_launcher" CACHE PATH "The RecompLauncher tree")
# Linux (the Steam Deck, tools/build-linux.sh): the launcher too, drawn with SDL's GPU API (the recomp_launcher patch).
if(NOT EXISTS "${RECOMP_LAUNCHER_DIR}/RecompLauncher.cmake")
    message(FATAL_ERROR "RecompLauncher (${RECOMP_LAUNCHER_DIR}) is missing. Run tools/build.ps1 (tools/build-linux.sh on Linux).")
endif()
include("${RECOMP_LAUNCHER_DIR}/RecompLauncher.cmake")
# A development build reads this machine's game folder; the public package asks the player for their own.
set(RBB_LAUNCHER_GAME_ROOT "")
if(NOT RBB_PUBLIC)
    set(RBB_LAUNCHER_GAME_ROOT DEFAULT_GAME_ROOT "${RBB_GAME_ROOT}")
endif()
recomp_launcher_add(rbb_launcher
    OUTPUT_NAME "Rock Band Blitz Launcher"
    GAME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/launcher"
    RC "${CMAKE_CURRENT_SOURCE_DIR}/res/launcher.rc"
    SDK_DIR "${REXSDK_DIR}"
    INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/res"
    ${RBB_LAUNCHER_GAME_ROOT})
# The game reads which of the launcher's player profiles it runs with (src/options.cpp, ConfigureProfile).
recomp_launcher_add_profiles(rbb SDK_DIR "${REXSDK_DIR}")
add_dependencies(rbb rbb_launcher)
if(WIN32)
    # rbb.exe's file properties and icon (res/game.rc). res/icon.ico is the project's own drum icon (res/icon.svg,
    # drawn for this project), in both executables and the public package.
    target_sources(rbb PRIVATE res/game.rc)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/icon.ico")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/res/icon.ico")
        target_compile_definitions(rbb PRIVATE RECOMP_HAS_ICON)
        target_compile_definitions(rbb_launcher PRIVATE RECOMP_HAS_ICON)
        set_source_files_properties(res/game.rc res/launcher.rc PROPERTIES
            OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/icon.ico;${CMAKE_CURRENT_SOURCE_DIR}/res/icon.png")
    endif()
endif()

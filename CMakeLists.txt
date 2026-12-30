cmake_minimum_required(VERSION 3.20)
project(DoomSNESRecomp C CXX)

set(CMAKE_C_STANDARD 11)

# Release pin for lobby matching. Release builds stamp the VERSION file so two
# peers can prove they are the same build; everything else stamps "dev".
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" _GAME_VER_RAW)
string(STRIP "${_GAME_VER_RAW}" GAME_RELEASE_VERSION)
set(SNESRECOMP_BUILD_VERSION "" CACHE STRING
    "Lobby release pin (empty = Release uses VERSION, else dev)")
if(SNESRECOMP_BUILD_VERSION STREQUAL "")
    get_property(_is_multi GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if(_is_multi)
        set(SNESRECOMP_BUILD_VERSION "$<IF:$<CONFIG:Release>,${GAME_RELEASE_VERSION},dev>")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
        set(SNESRECOMP_BUILD_VERSION "${GAME_RELEASE_VERSION}")
    else()
        set(SNESRECOMP_BUILD_VERSION "dev")
    endif()
endif()

option(DOOM_TOOLS_PREVIEW "Build the tools-only PreviewEngine launcher" OFF)

set(SNESRECOMP_ROOT "${CMAKE_SOURCE_DIR}/snesrecomp" CACHE PATH
    "Path to the snesrecomp checkout used by this game")
if(NOT EXISTS "${SNESRECOMP_ROOT}/runner/runner.cmake")
    message(FATAL_ERROR
        "snesrecomp submodule missing at ${SNESRECOMP_ROOT}.\n"
        "Run: git submodule update --init --recursive")
endif()
# Mod packages are part of every project, not an option. The launcher's Mods
# page, the .snesmod loader, the trusted-plugin registry and netplay's mod-set
# gate all hang off this one switch; a build without it cannot exchange mods
# with a peer that has them, and the framework says so at every lobby init.
# Must precede the include: runner.cmake reads it to add the loader sources.
set(SNESRECOMP_ENABLE_MODS ON CACHE BOOL
    "Mod package loader + trusted plugins (required for every title)" FORCE)
include(${SNESRECOMP_ROOT}/runner/runner.cmake)

# Optional local two-stage optimization of the GSU interpreter. Ordinary
# development/release builds remain independent of machine-local profiles.
set(DOOM_GSU_PROFILE_MODE "OFF" CACHE STRING "GSU profile optimization: OFF, GENERATE or USE")
set_property(CACHE DOOM_GSU_PROFILE_MODE PROPERTY STRINGS OFF GENERATE USE)
set(DOOM_GSU_PROFILE_DIR "" CACHE PATH "Directory containing this build's GSU compiler profiles")
if(NOT DOOM_GSU_PROFILE_MODE STREQUAL "OFF")
    if(NOT CMAKE_C_COMPILER_ID STREQUAL "GNU" OR NOT DOOM_GSU_PROFILE_DIR)
        message(FATAL_ERROR "GSU profiling requires GCC and DOOM_GSU_PROFILE_DIR")
    endif()
    if(DOOM_GSU_PROFILE_MODE STREQUAL "GENERATE")
        set_property(SOURCE ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c APPEND PROPERTY
            COMPILE_OPTIONS "-fprofile-generate=${DOOM_GSU_PROFILE_DIR}" "-fprofile-update=atomic")
        add_link_options("-fprofile-generate=${DOOM_GSU_PROFILE_DIR}")
    elseif(DOOM_GSU_PROFILE_MODE STREQUAL "USE")
        set_property(SOURCE ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c APPEND PROPERTY
            COMPILE_OPTIONS "-fprofile-use=${DOOM_GSU_PROFILE_DIR}" "-fprofile-correction")
    else()
        message(FATAL_ERROR "Unknown DOOM_GSU_PROFILE_MODE=${DOOM_GSU_PROFILE_MODE}")
    endif()
endif()

option(DOOM_NATIVE_OPTIMIZATIONS "Use the optimized native CPU, PPU and high-resolution renderer" OFF)
set(DOOM_NATIVE_PROFILE_MODE "OFF" CACHE STRING "Local GCC native profiling: OFF, GENERATE or USE")
set_property(CACHE DOOM_NATIVE_PROFILE_MODE PROPERTY STRINGS OFF GENERATE USE)
set(DOOM_NATIVE_PROFILE_DIR "" CACHE PATH "Local profiles for the optimized native core")
set(_doom_runner_sources ${SNESRECOMP_RUNNER_SOURCES})
if(DOOM_NATIVE_OPTIMIZATIONS AND NOT SNESRECOMP_ENABLE_TRACE AND NOT SNES_COSIM
        AND DOOM_GSU_PROFILE_MODE STREQUAL "OFF")
    # Keep the interpreter, its bus and the Super FX in the same translation
    # unit. The standalone tests and debugger retain the regular runner list.
    set(_doom_native_root "${SNESRECOMP_RUNNER_ROOT}/src")
    list(REMOVE_ITEM _doom_runner_sources
        ${_doom_native_root}/snes/interp816.c ${_doom_native_root}/snes/interp_bridge.c
        ${_doom_native_root}/cpu_state.c ${_doom_native_root}/snes/cart.c
        ${_doom_native_root}/snes/superfx.c)
    list(APPEND _doom_runner_sources src/doom_cpu_core.c)
    get_source_file_property(_doom_cpu_defs ${_doom_native_root}/cpu_state.c COMPILE_DEFINITIONS)
    set_property(SOURCE src/doom_cpu_core.c APPEND PROPERTY COMPILE_DEFINITIONS
        ${_doom_cpu_defs} SUPERFX_RECORD_HISTORY=0)
    set(_doom_profile_sources src/doom_cpu_core.c
        ${_doom_native_root}/snes/snes.c ${_doom_native_root}/snes/dma.c
        ${_doom_native_root}/snes/apu.c ${_doom_native_root}/snes/dsp.c
        ${_doom_native_root}/snes/spc.c ${_doom_native_root}/snes/ppu.c)
endif()

add_executable(DoomSNESRecomp
    ${_doom_runner_sources}
    src/main.c
    src/host_contract.c
    src/game_rtl.c
    src/gen_stubs.c
    src/doom_video.c
    src/doom_renderer.c
    src/doom_editor_patch.c
    src/doom_presentation.c
    src/doom_debug.c
    src/doom_input.c
    src/doom_native_mouse.c
    src/doom_cheats.c
    src/doom_music.c
    src/doom_episodes.c
    src/doom_rotations.cpp
    src/doom_rotation_mod.c
    src/doom_crosshair.c
    src/doom_faces.c
    src/doom_infighting.c
)

if(DOOM_NATIVE_OPTIMIZATIONS)
    target_compile_definitions(DoomSNESRecomp PRIVATE
        SNESRECOMP_PPU_TILE_SPAN=1 SNESRECOMP_PPU_EMPTY_SPRITE_ROWS=1
        SNESRECOMP_PPU_FIXED_PALETTE_CACHE=1 DOOM_DIRECT_HOST_GEOMETRY_DEFAULT=1)
endif()
if(NOT DOOM_NATIVE_PROFILE_MODE STREQUAL "OFF")
    if(NOT CMAKE_C_COMPILER_ID STREQUAL "GNU" OR NOT DOOM_NATIVE_PROFILE_DIR OR NOT _doom_profile_sources)
        message(FATAL_ERROR "Native profiling needs GCC, DOOM_NATIVE_PROFILE_DIR and the optimized non-trace CPU core")
    endif()
    if(DOOM_NATIVE_PROFILE_MODE STREQUAL "GENERATE")
        set(_doom_profile_flags "-fprofile-generate=${DOOM_NATIVE_PROFILE_DIR}" -fprofile-update=atomic)
        target_link_options(DoomSNESRecomp PRIVATE "-fprofile-generate=${DOOM_NATIVE_PROFILE_DIR}")
    elseif(DOOM_NATIVE_PROFILE_MODE STREQUAL "USE")
        # A development edit can change the control flow of one profiled
        # function. Let GCC warn and optimize that function without counts.
        set(_doom_profile_flags "-fprofile-use=${DOOM_NATIVE_PROFILE_DIR}" -fprofile-correction -Wno-error=coverage-mismatch)
    else()
        message(FATAL_ERROR "Unknown DOOM_NATIVE_PROFILE_MODE=${DOOM_NATIVE_PROFILE_MODE}")
    endif()
    # These files are shared with unit tests. Only train the game executable.
    foreach(_flag IN LISTS _doom_profile_flags)
        set_property(SOURCE ${_doom_profile_sources} APPEND PROPERTY COMPILE_OPTIONS
            "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,DoomSNESRecomp>:${_flag}>")
    endforeach()
endif()

option(DOOM_REPLAY_PROFILE "Instrument private renderer jobs for local performance investigation" OFF)
if(DOOM_REPLAY_PROFILE)
    set_property(SOURCE src/doom_renderer.c APPEND PROPERTY COMPILE_DEFINITIONS DOOM_REPLAY_PROFILE=1)
endif()
option(DOOM_DIAGNOSTIC_BUILD "Build that automatically writes a performance report ZIP" OFF)
option(DOOM_SINGLE_VIEW_EXPERIMENT "Compile isolated single-view high-resolution rendering research" OFF)
if(DOOM_SINGLE_VIEW_EXPERIMENT)
    set_property(SOURCE src/doom_renderer.c APPEND PROPERTY COMPILE_DEFINITIONS DOOM_SINGLE_VIEW_EXPERIMENT=1)
endif()
option(DOOM_TRIPLET_RESEARCH "Compile the opt-in background geometry research pipeline" OFF)
if(DOOM_TRIPLET_RESEARCH)
    set_property(SOURCE src/doom_renderer.c APPEND PROPERTY COMPILE_DEFINITIONS DOOM_TRIPLET_RESEARCH=1)
endif()
option(DOOM_SNESED_TEST "Enable the DoomSNESed test launcher and native level patches" OFF)

if(DOOM_TOOLS_PREVIEW)
    if(NOT WIN32 OR NOT DOOM_SNESED_TEST)
        message(FATAL_ERROR "PreviewEngine requires Windows and DOOM_SNESED_TEST")
    endif()
    target_sources(DoomSNESRecomp PRIVATE src/preview_engine_gate.c)
    target_compile_definitions(DoomSNESRecomp PRIVATE DOOM_TOOLS_PREVIEW=1)
    set_target_properties(DoomSNESRecomp PROPERTIES OUTPUT_NAME "PreviewEngine")
    target_link_libraries(DoomSNESRecomp PRIVATE user32)
endif()
if(DOOM_SNESED_TEST)
    add_library(DoomSNESAudio SHARED src/doom_audio_preview.c
        snesrecomp/runner/src/snes/apu.c snesrecomp/runner/src/snes/spc.c
        snesrecomp/runner/src/snes/dsp.c snesrecomp/runner/src/snes/dsp_shadow.c
        snesrecomp/runner/src/snes/audio_shadow.c)
    target_include_directories(DoomSNESAudio PRIVATE snesrecomp/runner/src)
    set_target_properties(DoomSNESAudio PROPERTIES PREFIX "" OUTPUT_NAME "DoomSNESAudio")
    add_dependencies(DoomSNESRecomp DoomSNESAudio)
    if(MINGW)
        target_link_options(DoomSNESAudio PRIVATE -static-libgcc)
    endif()
    target_sources(DoomSNESRecomp PRIVATE src/doom_editor.c)
    set_property(SOURCE src/main.c src/doom_editor.c APPEND PROPERTY
        COMPILE_DEFINITIONS DOOM_SNESED_TEST=1)
endif()
option(DOOM_ASYNC_PRESENTATION "Enable isolated native-view camera worker by default" ON)
if(DOOM_ASYNC_PRESENTATION)
    target_compile_definitions(DoomSNESRecomp PRIVATE DOOM_ASYNC_PRESENTATION_DEFAULT=1)
endif()
option(DOOM_ENABLE_IPO "Enable cross-file optimization for the Release game executable" OFF)
if(DOOM_ENABLE_IPO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _doom_ipo_supported OUTPUT _doom_ipo_error LANGUAGES C CXX)
    if(NOT _doom_ipo_supported)
        message(FATAL_ERROR "DOOM_ENABLE_IPO is unsupported by this toolchain: ${_doom_ipo_error}")
    endif()
    set_property(TARGET DoomSNESRecomp PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
endif()
if(DOOM_DIAGNOSTIC_BUILD)
    target_sources(DoomSNESRecomp PRIVATE src/doom_diagnostic.c)
    target_compile_definitions(DoomSNESRecomp PRIVATE DOOM_DIAGNOSTIC_BUILD=1)
    if(WIN32)
        target_link_libraries(DoomSNESRecomp PRIVATE shell32 advapi32)
    endif()
endif()

if(WIN32)
    option(DOOM_WINDOWS_CONSOLE "Open a Windows console beside the game" OFF)
    if(NOT DOOM_WINDOWS_CONSOLE)
        set_target_properties(DoomSNESRecomp PROPERTIES WIN32_EXECUTABLE TRUE)
        if(MSVC)
            target_link_options(DoomSNESRecomp PRIVATE /ENTRY:mainCRTStartup)
        endif()
    endif()
    enable_language(RC)
    target_sources(DoomSNESRecomp PRIVATE assets/windows/doom.rc)
    set_source_files_properties(assets/windows/doom.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/assets/windows/doom.ico")
    # Show the same release in Explorer, the launcher and lobby negotiation.
    if(GAME_RELEASE_VERSION MATCHES "^([0-9]+)[.]([0-9]+)([.]([0-9]+))?$")
        set(_patch "${CMAKE_MATCH_4}")
        if(_patch STREQUAL "")
            set(_patch 0)
        endif()
        set_property(SOURCE assets/windows/doom.rc APPEND PROPERTY COMPILE_DEFINITIONS
            "DOOM_FILE_VERSION=${CMAKE_MATCH_1},${CMAKE_MATCH_2},${_patch},0"
            "DOOM_VERSION_TEXT=${GAME_RELEASE_VERSION}")
    endif()
    target_include_directories(DoomSNESRecomp PRIVATE assets/windows)
endif()

# ROM identity. rom_identity.txt is the one place the digests live: the build
# turns it into snesrecomp_rom_identity.h (SNESRECOMP_ROM_EXPECTED_SHA256 and
# friends) for src/main.c, and tools/regen.sh, scripts/package_release.sh and
# the release workflow read the same file. A revision bump is one edit there.
set(DOOM_XBAND_TEST_IDENTITY_FILE "" CACHE FILEPATH "Local XBAND fixture identity; never use for a distributable build")
if(DOOM_XBAND_TEST_IDENTITY_FILE)
    if(NOT DOOM_XBAND_EXPERIMENT)
        message(FATAL_ERROR "A fixture ROM identity requires DOOM_XBAND_EXPERIMENT")
    endif()
    snesrecomp_rom_identity(DoomSNESRecomp "${DOOM_XBAND_TEST_IDENTITY_FILE}")
else()
    snesrecomp_rom_identity(DoomSNESRecomp ${CMAKE_SOURCE_DIR}/rom_identity.txt)
endif()

# Generated recompiler output. Not committed: it is derived from a copyrighted
# ROM, so every developer regenerates it locally from their own copy -- and a
# release does not ship it either. With -DSNESRECOMP_SETUP_HOST=ON and an empty
# src/gen/, this builds the SETUP HOST instead: the same executable minus the
# recompiled code, whose only path is the launcher's Generate & rebuild wizard.
# That is what release zips contain; the player's machine produces the
# playable binary from their own ROM. Without the option an empty src/gen/ is
# still a hard error (the framework owns the message).
set(DOOM_GENERATED_DIR "${CMAKE_SOURCE_DIR}/src/gen" CACHE PATH
    "Generated code directory (may be outside the source tree)")
snesrecomp_target_generated_code(DoomSNESRecomp ${DOOM_GENERATED_DIR})

# The mod catalog. This names WHERE the packages are; the framework owns the
# layout they are staged into beside the executable, and stages them on every
# build OF THE EXECUTABLE -- including the launcher's own Generate & rebuild on
# a player's machine, which builds only this target and would skip a sibling
# ALL target. mods/preloaded/packages/ holds reviewed, default-disabled
# packages; players install .snesmod archives through the launcher.
# snesrecomp/docs/MOD_PACKAGES.md.
#
# It used to be `snesrecomp_target_stage_dir(... ${CMAKE_SOURCE_DIR}/mods mods)`
# -- the destination spelled per title, which is how three ports in the same
# workspace ended up shipping an empty Mods page and nothing said so. Declaring
# it is now also enforced: a project with packages that never calls this fails
# to configure.
snesrecomp_target_mod_catalog(DoomSNESRecomp ${CMAKE_SOURCE_DIR}/mods/preloaded)
# Any other directory the game reads exe-relative (a translations/ table, ...)
# is staged with snesrecomp_target_stage_dir, never with a separate ALL target.

target_include_directories(DoomSNESRecomp PRIVATE
    ${SNESRECOMP_RUNNER_INCLUDE_DIRS}
    # common_rtl.c includes "config.h": the desktop key-map / Config contract
    # the framework host supplies (snesrecomp_target_desktop_host below).
    ${SNESRECOMP_ROOT}/runner/src/desktop
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/recomp
)
target_link_libraries(DoomSNESRecomp PRIVATE ${SNESRECOMP_RUNNER_LIBRARIES})
target_compile_definitions(DoomSNESRecomp PRIVATE
    SNES_GAME_VERSION="${SNESRECOMP_BUILD_VERSION}"
    SNES_GAME_TITLE="Doom"
)
snesrecomp_target_sdl(DoomSNESRecomp)

# The desktop host: launcher flow, ROM resolution, config.ini + [KeyMap],
# window + SDL/OpenGL presenters, audio, gamepads, the save-state browser and
# rewind filmstrip, the pacing clock, crash handlers and the post-mortem
# report. src/main.c is the shim that names this title and supplies its
# hooks; the host is the framework's and improves on a submodule pull.
# Add TIER2 once this port reads the interpreter-gap manifest after each run.
snesrecomp_target_desktop_host(DoomSNESRecomp)
# rom.cfg (the ROM the wizard set this project up from; git-ignored) is
# staged beside the executable when none is there yet, so the first launch
# opens on that dump rather than asking for one.
snesrecomp_target_rom_cache(DoomSNESRecomp)

# Shared Dear ImGui pre-boot launcher (ROM picker, verification, display /
# audio / input settings). Self-contained: it brings its own ImGui, GL link and
# staged assets, and defines RECOMP_LAUNCHER so src/main.c compiles its GUI path.
# Compact tools preview: no launcher, asset staging or code-generation wizard.
if(NOT DOOM_TOOLS_PREVIEW)
set(RECOMP_UI_ROOT "${CMAKE_SOURCE_DIR}/recomp-ui" CACHE PATH
    "Root directory of the recomp-ui launcher repo")
if(NOT EXISTS "${RECOMP_UI_ROOT}/recomp_ui.cmake")
    message(FATAL_ERROR
        "recomp-ui missing at ${RECOMP_UI_ROOT}.\n"
        "Run: git submodule update --init --recursive recomp-ui")
endif()
include(${RECOMP_UI_ROOT}/recomp_ui.cmake)
# BOXART stages launcher_assets/img/boxart.tga beside the exe; the launcher
# shows assets/img/boxart.tga by default. EXISTS-guarded in recomp_ui.cmake,
# so this configures cleanly before any art is fetched.
recomp_target_launcher_ui(DoomSNESRecomp CONSOLE snes
    BOXART "${CMAKE_SOURCE_DIR}/launcher_assets/img/boxart.tga")
target_compile_definitions(DoomSNESRecomp PRIVATE DOOM_LAUNCHER=1)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    option(DOOM_STEAM_DECK "Prefer the in-window ROM browser for Steam Deck" OFF)
    if(DOOM_STEAM_DECK)
        target_compile_definitions(DoomSNESRecomp PRIVATE DOOM_STEAM_DECK=1)
    endif()
endif()
set_property(SOURCE "${RECOMP_UI_ROOT}/src/common/backends/imgui/launcher_imgui.cpp"
    APPEND PROPERTY COMPILE_DEFINITIONS DOOM_DISPLAY_VERSION="${GAME_RELEASE_VERSION}")
target_sources(DoomSNESRecomp PRIVATE src/doom_launcher_xm.c)
if(DOOM_SNESED_TEST)
    set_property(SOURCE "${RECOMP_UI_ROOT}/src/common/backends/imgui/launcher_imgui.cpp"
        APPEND PROPERTY COMPILE_DEFINITIONS DOOM_SNESED_TEST=1)
endif()
add_custom_command(TARGET DoomSNESRecomp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/logo1.png"
            "$<TARGET_FILE_DIR:DoomSNESRecomp>/assets/img/logo1.png")

# The bundled XM decoder plays dread.xm in real time,including tracker loops.
add_custom_command(TARGET DoomSNESRecomp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:DoomSNESRecomp>/launcher_assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/launcher_assets/dread.xm"
            "${CMAKE_SOURCE_DIR}/launcher_assets/CLICK.wav"
            "${CMAKE_SOURCE_DIR}/launcher_assets/SELECT.wav"
            "${CMAKE_SOURCE_DIR}/launcher_assets/RETURN.wav"
            "${CMAKE_SOURCE_DIR}/launcher_assets/GOOD.wav"
            "${CMAKE_SOURCE_DIR}/launcher_assets/WRONG.wav"
            "${CMAKE_SOURCE_DIR}/launcher_assets/MUSIC.txt"
            "${CMAKE_SOURCE_DIR}/launcher_assets/PLAYER-LICENSE.txt"
            "$<TARGET_FILE_DIR:DoomSNESRecomp>/launcher_assets")
set_property(TARGET DoomSNESRecomp APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_SOURCE_DIR}/launcher_assets/dread.xm"
    "${CMAKE_SOURCE_DIR}/launcher_assets/CLICK.wav"
    "${CMAKE_SOURCE_DIR}/launcher_assets/SELECT.wav"
    "${CMAKE_SOURCE_DIR}/launcher_assets/RETURN.wav"
    "${CMAKE_SOURCE_DIR}/launcher_assets/GOOD.wav"
    "${CMAKE_SOURCE_DIR}/launcher_assets/WRONG.wav"
    "${CMAKE_SOURCE_DIR}/launcher_assets/MUSIC.txt"
    "${CMAKE_SOURCE_DIR}/launcher_assets/PLAYER-LICENSE.txt")

# Generate & rebuild from inside the launcher: pick ROM -> recompile locally
# -> cmake --build -> relaunch. The implementation is the framework's; this
# project contributes no configuration (snesrecomp_codegen_host_autowire in
# src/main.c). recomp-ui/src is on the include path because the host speaks
# RecompLauncherCGameInfo.
target_sources(DoomSNESRecomp PRIVATE
    ${SNESRECOMP_ROOT}/host/snesrecomp_codegen_host.c)
target_include_directories(DoomSNESRecomp PRIVATE
    ${SNESRECOMP_ROOT}/host
    ${RECOMP_UI_ROOT}/src)

else()
    target_compile_options(DoomSNESRecomp PRIVATE $<$<COMPILE_LANG_AND_ID:C,GNU>:-Os> $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Os>)
    if(MINGW)
        target_compile_options(DoomSNESRecomp PRIVATE -ffunction-sections)
        target_link_options(DoomSNESRecomp PRIVATE -Wl,--gc-sections -s)
    endif()
endif()

option(DOOM_XBAND_EXPERIMENT "Build isolated XBAND setup/protocol research prototype" OFF)
if(DOOM_XBAND_EXPERIMENT)
    if(DOOM_SNESED_TEST OR DOOM_DIAGNOSTIC_BUILD)
        message(FATAL_ERROR "Use a separate build directory for the XBAND experiment")
    endif()
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_protocol.c src/doom_xband_bot.c src/doom_xband_local.cpp src/doom_xband_engine.c src/doom_xband_level.c src/doom_xband_runtime.c src/doom_xband_bus.c src/doom_xband_simulation.c src/doom_xband_session.c src/doom_xband_link.c src/doom_xband_sight.c src/doom_xband_controls.c src/doom_xband_settings.c)
    target_include_directories(DoomSNESRecomp PRIVATE ${SNESRECOMP_ROOT}/lib/recomp-net/src)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_udp.c src/doom_xband_link_test_main.c src/doom_xband_lobby.c src/doom_xband_hud.c src/doom_xband_vote.c)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_native_bot.c)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_navigation.c)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_grid.c)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_ballot.c)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_menu.c)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_pregame.c)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_ice.c)
    target_sources(DoomSNESRecomp PRIVATE src/doom_xband_online.c)
    target_compile_features(DoomSNESRecomp PRIVATE cxx_std_17)
    target_compile_definitions(DoomSNESRecomp PRIVATE DOOM_XBAND_EXPERIMENT=1)
    set(DOOM_CHAT_SOUNDS
        "${CMAKE_SOURCE_DIR}/launcher_assets/CHATSEND.wav"
        "${CMAKE_SOURCE_DIR}/launcher_assets/CHATRECEIVE.wav")
    add_custom_command(TARGET DoomSNESRecomp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${DOOM_CHAT_SOUNDS}
            "$<TARGET_FILE_DIR:DoomSNESRecomp>/launcher_assets"
        VERBATIM)
    set_property(TARGET DoomSNESRecomp APPEND PROPERTY LINK_DEPENDS ${DOOM_CHAT_SOUNDS})
    snesrecomp_enable_recomp_net(DoomSNESRecomp)
endif()

include(CTest)
include(cmake/DoomUpdates.cmake)

if(BUILD_TESTING)
    add_executable(doom_quiescent_index_test tests/test_doom_quiescent_index.c)
    target_include_directories(doom_quiescent_index_test PRIVATE ${SNESRECOMP_RUNNER_ROOT}/src/snes)
    add_test(NAME doom_quiescent_index COMMAND doom_quiescent_index_test)
    add_executable(doom_compact_rays_test tests/test_doom_compact_rays.c)
    target_include_directories(doom_compact_rays_test PRIVATE src)
    if(NOT MSVC)
        target_link_libraries(doom_compact_rays_test PRIVATE m)
    endif()
    add_test(NAME doom_compact_rays COMMAND doom_compact_rays_test)
    if(DOOM_XBAND_EXPERIMENT)
        add_test(NAME doom_xband_udp COMMAND DoomSNESRecomp --xband-udp-test)
        add_executable(doom_xband_lobby_test tests/test_doom_xband_lobby.c src/doom_xband_lobby.c src/doom_xband_vote.c src/doom_xband_settings.c
            ${SNESRECOMP_ROOT}/lib/recomp-net/src/platform/rnet_platform.c)
        target_include_directories(doom_xband_lobby_test PRIVATE src ${RECOMP_UI_ROOT}/src
            ${SNESRECOMP_ROOT}/lib/recomp-net/src ${SNESRECOMP_ROOT}/lib/recomp-net/include)
        if(WIN32)
            target_link_libraries(doom_xband_lobby_test PRIVATE ws2_32 bcrypt)
        endif()
        add_test(NAME doom_xband_lobby COMMAND doom_xband_lobby_test)
        # A separate process keeps the auth test independent of Winsock setup
        # by the loopback server, SDL, LAN discovery or the WebSocket client.
        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            set(_rnet "${SNESRECOMP_ROOT}/lib/recomp-net")
            add_executable(doom_xband_signin_test tests/test_doom_xband_signin.c
                ${_rnet}/src/auth/rnet_auth.c ${_rnet}/src/auth/rnet_sha256.c
                ${_rnet}/src/platform/rnet_platform.c)
            target_include_directories(doom_xband_signin_test PRIVATE ${_rnet}/include ${_rnet}/src)
            if(WIN32)
                target_link_libraries(doom_xband_signin_test PRIVATE ws2_32 bcrypt)
            else()
                find_package(Threads REQUIRED)
                target_link_libraries(doom_xband_signin_test PRIVATE Threads::Threads)
            endif()
            add_test(NAME doom_xband_signin COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_doom_xband_signin.py"
                "$<TARGET_FILE:doom_xband_signin_test>")
            set_tests_properties(doom_xband_signin PROPERTIES TIMEOUT 40)
        endif()
        add_executable(doom_xband_hud_test tests/test_doom_xband_hud.c src/doom_xband_hud.c
            ${SNESRECOMP_ROOT}/runner/src/snes_overlay_draw.c)
        target_include_directories(doom_xband_hud_test PRIVATE src ${SNESRECOMP_ROOT}/runner/src)
        add_test(NAME doom_xband_hud COMMAND doom_xband_hud_test)
        add_executable(doom_xband_vote_test tests/test_doom_xband_vote.c src/doom_xband_vote.c)
        target_include_directories(doom_xband_vote_test PRIVATE src)
        add_test(NAME doom_xband_vote COMMAND doom_xband_vote_test)
        add_executable(doom_xband_menu_test tests/test_doom_xband_menu.c src/doom_xband_menu.c src/doom_xband_vote.c)
        target_include_directories(doom_xband_menu_test PRIVATE src)
        if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
            add_test(NAME doom_xband_menu COMMAND doom_xband_menu_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        endif()
    endif()
    add_executable(doom_xband_protocol_test tests/test_doom_xband_protocol.c src/doom_xband_protocol.c)
    target_include_directories(doom_xband_protocol_test PRIVATE src)
    add_test(NAME doom_xband_protocol COMMAND doom_xband_protocol_test)
    add_executable(doom_xband_bot_test tests/test_doom_xband_bot.c src/doom_xband_bot.c src/doom_xband_protocol.c)
    target_include_directories(doom_xband_bot_test PRIVATE src)
    add_test(NAME doom_xband_bot COMMAND doom_xband_bot_test)
    add_executable(doom_xband_engine_test tests/test_doom_xband_engine.c src/doom_xband_engine.c src/doom_xband_bus.c src/doom_xband_simulation.c src/doom_xband_settings.c src/doom_xband_level.c src/doom_xband_sight.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c ${SNESRECOMP_ROOT}/runner/src/crc32.c)
    target_include_directories(doom_xband_engine_test PRIVATE src ${SNESRECOMP_ROOT}/runner/src)
    target_sources(doom_xband_engine_test PRIVATE src/doom_xband_native_bot.c src/doom_xband_controls.c)
    target_sources(doom_xband_engine_test PRIVATE src/doom_xband_navigation.c)
    target_sources(doom_xband_engine_test PRIVATE src/doom_xband_grid.c)
    add_executable(doom_xband_session_test tests/test_doom_xband_session.c src/doom_xband_session.c
        src/doom_xband_simulation.c src/doom_xband_engine.c src/doom_xband_level.c
        src/doom_xband_sight.c src/doom_xband_settings.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c ${SNESRECOMP_ROOT}/runner/src/crc32.c)
    target_include_directories(doom_xband_session_test PRIVATE src ${SNESRECOMP_ROOT}/runner/src)
    add_executable(doom_xband_link_test tests/test_doom_xband_link.c src/doom_xband_link.c
        src/doom_xband_ballot.c src/doom_xband_vote.c
        src/doom_xband_session.c src/doom_xband_simulation.c src/doom_xband_engine.c
        src/doom_xband_level.c src/doom_xband_sight.c src/doom_xband_settings.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c ${SNESRECOMP_ROOT}/runner/src/crc32.c
        ${SNESRECOMP_ROOT}/lib/recomp-net/src/auth/rnet_sha256.c)
    target_include_directories(doom_xband_link_test PRIVATE src ${SNESRECOMP_ROOT}/runner/src ${SNESRECOMP_ROOT}/lib/recomp-net/src)
    target_sources(doom_xband_link_test PRIVATE src/doom_xband_udp.c
        ${SNESRECOMP_ROOT}/lib/recomp-net/src/platform/rnet_platform.c)
    target_include_directories(doom_xband_link_test PRIVATE ${SNESRECOMP_ROOT}/lib/recomp-net/include)
    if(WIN32)
        target_link_libraries(doom_xband_link_test PRIVATE ws2_32 bcrypt)
    endif()
    add_test(NAME doom_xband_ballot COMMAND doom_xband_link_test --ballot)
    add_executable(doom_xband_controls_test tests/test_doom_xband_controls.c src/doom_xband_controls.c)
    target_include_directories(doom_xband_controls_test PRIVATE src)
    add_test(NAME doom_xband_controls COMMAND doom_xband_controls_test)
    add_executable(doom_xband_settings_test tests/test_doom_xband_settings.c src/doom_xband_settings.c)
    target_include_directories(doom_xband_settings_test PRIVATE src)
    target_compile_definitions(doom_xband_settings_test PRIVATE DOOM_XBAND_EXPERIMENT=1)
    add_test(NAME doom_xband_settings COMMAND doom_xband_settings_test "${CMAKE_BINARY_DIR}/xband-settings-test.ini")
    add_executable(doom_xband_rotations_test tests/doom_rotations_test.cpp src/doom_rotations.cpp)
    target_include_directories(doom_xband_rotations_test PRIVATE src)
    target_compile_features(doom_xband_rotations_test PRIVATE cxx_std_17)
    target_compile_definitions(doom_xband_rotations_test PRIVATE DOOM_XBAND_EXPERIMENT=1)
    if(EXISTS "${CMAKE_SOURCE_DIR}/DOOM.WAD")
        add_test(NAME doom_xband_rotations COMMAND doom_xband_rotations_test "${CMAKE_SOURCE_DIR}/DOOM.WAD" "${CMAKE_BINARY_DIR}/xband-rotation-test/sprites")
    endif()
    add_executable(doom_xband_marine_capture_test tests/test_doom_xband_marine_capture.c src/doom_xband_settings.c src/doom_rotations.cpp)
    target_include_directories(doom_xband_marine_capture_test PRIVATE src)
    target_compile_features(doom_xband_marine_capture_test PRIVATE cxx_std_17)
    target_compile_definitions(doom_xband_marine_capture_test PRIVATE DOOM_XBAND_EXPERIMENT=1)
    if(NOT MSVC)
        target_link_libraries(doom_xband_marine_capture_test PRIVATE m)
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/DOOM.WAD" AND EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_xband_marine_capture COMMAND doom_xband_marine_capture_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc" "${CMAKE_SOURCE_DIR}/DOOM.WAD" "${CMAKE_BINARY_DIR}/xband-marine-capture/sprites")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_xband_engine_context COMMAND doom_xband_engine_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    set(DOOM_XBAND_TEST_SRAM "" CACHE FILEPATH "Optional local gameplay SRAM fixture for offline XBAND native engine tests")
    set(DOOM_XBAND_TEST_DOOR_WORLD "" CACHE FILEPATH "Optional local Nuclear Plant world snapshot for native door regression")
    set(DOOM_XBAND_TEST_DOOR_ROM "" CACHE FILEPATH "Local ROM matching the door world snapshot's fingerprint")
    if(DOOM_XBAND_TEST_DOOR_WORLD AND DOOM_XBAND_TEST_DOOR_ROM)
        add_test(NAME doom_xband_ceiling_players COMMAND doom_xband_engine_test "${DOOM_XBAND_TEST_DOOR_ROM}" --bot-snapshot "${DOOM_XBAND_TEST_DOOR_WORLD}" 2000)
        add_test(NAME doom_xband_bot_pursuit COMMAND doom_xband_engine_test "${DOOM_XBAND_TEST_DOOR_ROM}" --bot-pursuit "${DOOM_XBAND_TEST_DOOR_WORLD}" 4000)
    endif()
    if(DOOM_XBAND_TEST_SRAM AND EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_xband_engine_native COMMAND doom_xband_engine_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc" "${DOOM_XBAND_TEST_SRAM}")
        add_test(NAME doom_xband_session_native COMMAND doom_xband_session_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc" "${DOOM_XBAND_TEST_SRAM}")
        add_test(NAME doom_xband_link_native COMMAND doom_xband_link_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc" "${DOOM_XBAND_TEST_SRAM}")
    endif()
    add_executable(doom_radius_filter_test tests/test_doom_radius_filter.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_radius_filter_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_radius_filter COMMAND doom_radius_filter_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_radius_range_test tests/test_doom_radius_range.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_radius_range_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_radius_range COMMAND doom_radius_range_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_animation_queues_test tests/test_doom_animation_queues.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_animation_queues_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_animation_queues COMMAND doom_animation_queues_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_animation_iterator_test tests/test_doom_animation_iterator.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_animation_iterator_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_animation_iterator COMMAND doom_animation_iterator_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_movable_lifecycle_test tests/test_doom_movable_lifecycle.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_movable_lifecycle_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_movable_lifecycle COMMAND doom_movable_lifecycle_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_ammo_pickup_test tests/test_doom_ammo_pickup.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_ammo_pickup_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_ammo_pickup COMMAND doom_ammo_pickup_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_item_gate_test tests/test_doom_item_gate.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_item_gate_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_item_gate COMMAND doom_item_gate_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_object_contact_test tests/test_doom_object_contact.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_object_contact_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_object_contact COMMAND doom_object_contact_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_projectile_clearance_test tests/test_doom_projectile_clearance.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_projectile_clearance_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_projectile_clearance COMMAND doom_projectile_clearance_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_enemy_clearance_test tests/test_doom_enemy_clearance.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_enemy_clearance_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_enemy_clearance COMMAND doom_enemy_clearance_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_player_pipeline_test tests/test_doom_player_pipeline.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_player_pipeline_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_player_pipeline COMMAND doom_player_pipeline_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_bsp_sector_test tests/test_doom_bsp_sector.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_bsp_sector_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_bsp_sector COMMAND doom_bsp_sector_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_sector_links_test tests/test_doom_sector_links.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_sector_links_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_sector_links COMMAND doom_sector_links_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_slide_test tests/test_doom_slide.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_slide_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_slide COMMAND doom_slide_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_clipped_move_test tests/test_doom_clipped_move.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_clipped_move_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_clipped_move COMMAND doom_clipped_move_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_line_side_test tests/test_doom_line_side.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_line_side_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_line_side COMMAND doom_line_side_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_player_clearance_test tests/test_doom_player_clearance.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_player_clearance_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_player_clearance COMMAND doom_player_clearance_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_object_filter_test tests/test_doom_object_filter.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_object_filter_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_object_filter COMMAND doom_object_filter_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_move_sectors_test tests/test_doom_move_sectors.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_move_sectors_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_move_sectors COMMAND doom_move_sectors_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_move_candidates_test tests/test_doom_move_candidates.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_move_candidates_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_move_candidates COMMAND doom_move_candidates_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_move_coordinates_test tests/test_doom_move_coordinates.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_move_coordinates_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_move_coordinates COMMAND doom_move_coordinates_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    set(DOOM_REFERENCE_SOURCE_DIR "C:/projects/doom-fx-reference/source" CACHE PATH
        "Original DOOM-FX assembly for source parity tests")
    add_executable(doom_object_angle_test tests/test_doom_object_angle.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_object_angle_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${DOOM_REFERENCE_SOURCE_DIR}/sincos.a" AND EXISTS "${DOOM_REFERENCE_SOURCE_DIR}/InverseTable.bin")
        add_test(NAME doom_object_angle COMMAND doom_object_angle_test
            "${CMAKE_SOURCE_DIR}/Doom (USA).sfc" "${DOOM_REFERENCE_SOURCE_DIR}/InverseTable.bin"
            "${DOOM_REFERENCE_SOURCE_DIR}/sincos.a")
    else()
        message(STATUS "Object-angle source oracle not registered: original assembly tables unavailable")
    endif()
    add_executable(doom_player_velocity_test tests/test_doom_player_velocity.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_player_velocity_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${DOOM_REFERENCE_SOURCE_DIR}/sincos.a")
        add_test(NAME doom_player_velocity COMMAND doom_player_velocity_test
            "${CMAKE_SOURCE_DIR}/Doom (USA).sfc" "${DOOM_REFERENCE_SOURCE_DIR}/sincos.a")
    else()
        message(STATUS "Physics source oracle not registered: set DOOM_REFERENCE_SOURCE_DIR to the original assembly source")
    endif()
    add_executable(doom_player_gate_test tests/test_doom_player_gate.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_player_gate_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_player_gate COMMAND doom_player_gate_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_gravity_test tests/test_doom_gravity.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_gravity_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_gravity COMMAND doom_gravity_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_episodes_test tests/test_doom_episodes.c)
    target_include_directories(doom_episodes_test PRIVATE src ${SNESRECOMP_RUNNER_INCLUDE_DIRS})
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_episodes COMMAND doom_episodes_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_cheats_test tests/test_doom_cheats.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_cheats_test PRIVATE src
        ${SNESRECOMP_RUNNER_INCLUDE_DIRS} ${SNESRECOMP_ROOT}/runner/src/desktop)
    snesrecomp_target_sdl(doom_cheats_test)
    add_executable(doom_infighting_test tests/test_doom_infighting.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_infighting_test PRIVATE src ${SNESRECOMP_RUNNER_INCLUDE_DIRS})
    if(NOT MSVC)
        target_link_libraries(doom_infighting_test PRIVATE m)
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_infighting COMMAND doom_infighting_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
        add_test(NAME doom_cheats COMMAND doom_cheats_test "${CMAKE_SOURCE_DIR}/Doom (USA).sfc")
    endif()
    add_executable(doom_input_test tests/test_doom_input.c)
    target_include_directories(doom_input_test PRIVATE src)
    if(NOT MSVC)
        target_link_libraries(doom_input_test PRIVATE m)
    endif()
    add_test(NAME doom_input COMMAND doom_input_test)
    add_executable(doom_input_adapter_test tests/test_doom_input_adapter.c src/doom_native_mouse.c
        ${SNESRECOMP_ROOT}/runner/src/snes/joypad.c ${SNESRECOMP_ROOT}/runner/src/snes/mouse_serial.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_input_adapter_test PRIVATE src
        ${SNESRECOMP_RUNNER_INCLUDE_DIRS} ${SNESRECOMP_ROOT}/runner/src/desktop)
    snesrecomp_target_sdl(doom_input_adapter_test)
    if(NOT MSVC)
        target_link_libraries(doom_input_adapter_test PRIVATE m)
    endif()
    add_test(NAME doom_input_adapter COMMAND doom_input_adapter_test)
    add_executable(doom_native_mouse_adapter_test tests/test_doom_native_mouse_adapter.c
        ${SNESRECOMP_ROOT}/runner/src/snes/joypad.c ${SNESRECOMP_ROOT}/runner/src/snes/mouse_serial.c)
    target_include_directories(doom_native_mouse_adapter_test PRIVATE src
        ${SNESRECOMP_RUNNER_INCLUDE_DIRS} ${SNESRECOMP_ROOT}/runner/src/desktop)
    snesrecomp_target_sdl(doom_native_mouse_adapter_test)
    if(NOT MSVC)
        target_link_libraries(doom_native_mouse_adapter_test PRIVATE m)
    endif()
    add_test(NAME doom_native_mouse_adapter COMMAND doom_native_mouse_adapter_test)

    add_executable(host_clock_test ${SNESRECOMP_ROOT}/tests/host/host_clock_test.c
        ${SNESRECOMP_ROOT}/runner/src/desktop/host_clock.c)
    target_include_directories(host_clock_test PRIVATE ${SNESRECOMP_ROOT}/runner/src/desktop)
    if(MSVC)
        target_compile_options(host_clock_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(host_clock_test PRIVATE -UNDEBUG)
        target_link_libraries(host_clock_test PRIVATE m)
    endif()
    add_test(NAME host_clock COMMAND host_clock_test)
    add_executable(doom_osd_test ${SNESRECOMP_ROOT}/tests/osd/osd_test.c
        ${SNESRECOMP_ROOT}/runner/src/snes_osd.c)
    target_include_directories(doom_osd_test PRIVATE ${SNESRECOMP_RUNNER_INCLUDE_DIRS})
    snesrecomp_target_sdl(doom_osd_test)
    if(NOT MSVC)
        target_link_libraries(doom_osd_test PRIVATE m)
    endif()
    add_test(NAME doom_osd COMMAND doom_osd_test)
    add_executable(doom_rotations_test tests/doom_rotations_test.cpp src/doom_rotations.cpp)
    add_executable(doom_crosshair_test tests/test_doom_crosshair.c)
    target_include_directories(doom_crosshair_test PRIVATE src)
    add_test(NAME doom_crosshair COMMAND doom_crosshair_test)
    add_executable(doom_face_events_test tests/test_doom_face_events.c)
    target_include_directories(doom_face_events_test PRIVATE src)
    add_test(NAME doom_face_events COMMAND doom_face_events_test)
    if(DOOM_XBAND_EXPERIMENT)
        add_executable(doom_lobby_sounds_test tests/test_doom_lobby_sounds.cpp)
        target_compile_features(doom_lobby_sounds_test PRIVATE cxx_std_17)
        target_compile_definitions(doom_lobby_sounds_test PRIVATE DOOM_XBAND_EXPERIMENT=1)
        target_include_directories(doom_lobby_sounds_test PRIVATE src "${RECOMP_UI_ROOT}/src/common/backends/imgui")
        add_test(NAME doom_lobby_sounds COMMAND doom_lobby_sounds_test "${CMAKE_SOURCE_DIR}/launcher_assets")
    endif()
    target_include_directories(doom_rotations_test PRIVATE src)
    set(DOOM_TEST_WAD "" CACHE FILEPATH "Optional user-owned Doom/Ultimate Doom IWAD for rotation tests")
    if(DOOM_TEST_WAD)
        add_test(NAME doom_rotations COMMAND doom_rotations_test "${DOOM_TEST_WAD}" "${CMAKE_BINARY_DIR}/rotation-test/sprites")
    endif()
    add_executable(doom_resolution_test tests/test_doom_resolution.c src/doom_rotations.cpp)
    target_include_directories(doom_resolution_test PRIVATE src)
    if(NOT MSVC)
        target_link_libraries(doom_resolution_test PRIVATE m)
    endif()
    add_test(NAME doom_resolution COMMAND doom_resolution_test)
    if(DOOM_TEST_WAD)
        add_test(NAME doom_rotation_capture COMMAND doom_resolution_test "${DOOM_TEST_WAD}" "${CMAKE_BINARY_DIR}/rotation-capture-test/sprites")
    endif()
    add_executable(doom_automap_test tests/test_doom_automap.c)
    target_include_directories(doom_automap_test PRIVATE src)
    if(NOT MSVC)
        target_link_libraries(doom_automap_test PRIVATE m)
    endif()
    add_test(NAME doom_automap COMMAND doom_automap_test)
    add_executable(doom_weapon_test tests/test_doom_weapon.c)
    target_include_directories(doom_weapon_test PRIVATE src)
    if(NOT MSVC)
        target_link_libraries(doom_weapon_test PRIVATE m)
    endif()
    add_test(NAME doom_weapon COMMAND doom_weapon_test)
    add_executable(apu_frame_clock_test tests/test_apu_frame_clock.c)
    target_include_directories(apu_frame_clock_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    add_test(NAME apu_frame_clock COMMAND apu_frame_clock_test)
    add_executable(superfx_replay_history_test tests/test_superfx_replay_history.c
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(superfx_replay_history_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    add_test(NAME superfx_replay_history COMMAND superfx_replay_history_test)
    add_executable(superfx_pixel_flush_test tests/test_superfx_pixel_flush.c)
    target_include_directories(superfx_pixel_flush_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    add_test(NAME superfx_pixel_flush COMMAND superfx_pixel_flush_test)
    add_executable(superfx_opcode_cache_test tests/test_superfx_opcode_cache.c)
    target_include_directories(superfx_opcode_cache_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    add_test(NAME superfx_opcode_cache COMMAND superfx_opcode_cache_test)
    add_executable(superfx_dispatch_test tests/test_superfx_dispatch.c)
    target_include_directories(superfx_dispatch_test PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    add_test(NAME superfx_dispatch COMMAND superfx_dispatch_test)
    add_executable(doom_video_test tests/test_doom_video.c src/doom_video.c)
    target_include_directories(doom_video_test PRIVATE src)
    if(NOT MSVC)
        target_link_libraries(doom_video_test PRIVATE m)
    endif()
    add_test(NAME doom_video COMMAND doom_video_test)

    add_executable(doom_native_upscale_test tests/test_doom_native_upscale.c)
    target_include_directories(doom_native_upscale_test PRIVATE src)
    add_test(NAME doom_native_upscale COMMAND doom_native_upscale_test)

    add_executable(doom_projection_test tests/doom_projection_test.c)
    if(NOT MSVC)
        target_link_libraries(doom_projection_test PRIVATE m)
    endif()
    add_test(NAME doom_projection COMMAND doom_projection_test)

    add_executable(doom_shading_test tests/doom_shading_test.c)
    if(NOT MSVC)
        target_link_libraries(doom_shading_test PRIVATE m)
    endif()
    add_test(NAME doom_shading COMMAND doom_shading_test)

    # Manual real-driver check; headless CI need not provide OpenGL 3.3.
    add_executable(glsl_storage_probe EXCLUDE_FROM_ALL tests/glsl_storage_probe.c
        ${SNESRECOMP_ROOT}/runner/src/util.c
        ${SNESRECOMP_ROOT}/third_party/gl_core/gl_core_3_1.c)
    target_include_directories(glsl_storage_probe PRIVATE ${SNESRECOMP_RUNNER_INCLUDE_DIRS})
    snesrecomp_target_sdl(glsl_storage_probe)
    snesrecomp_target_glsl_shader(glsl_storage_probe)

    add_executable(doom_presentation_test tests/test_doom_presentation.c
        src/doom_video.c src/doom_presentation.c src/doom_rotations.cpp)
    target_include_directories(doom_presentation_test PRIVATE src
        ${SNESRECOMP_RUNNER_INCLUDE_DIRS} ${SNESRECOMP_ROOT}/runner/src/desktop)
    snesrecomp_target_sdl(doom_presentation_test)
    if(NOT MSVC)
        target_link_libraries(doom_presentation_test PRIVATE m)
    endif()
    add_test(NAME doom_presentation COMMAND doom_presentation_test)

    add_executable(doom_ppu_state_test tests/test_doom_ppu_state.c
        snesrecomp/runner/src/snes/ppu_legacy.c)
    target_include_directories(doom_ppu_state_test PRIVATE src snesrecomp/runner/src)
    target_compile_definitions(doom_ppu_state_test PRIVATE SNESRECOMP_REVERSE_DEBUG=0)
    if(NOT MSVC)
        target_link_libraries(doom_ppu_state_test PRIVATE m)
    endif()
    add_test(NAME doom_ppu_state COMMAND doom_ppu_state_test)

    add_executable(doom_renderer_state_test tests/doom_renderer_state_test.c src/doom_rotations.cpp
        src/doom_editor_patch.c ${SNESRECOMP_ROOT}/runner/src/sha256.c)
    target_include_directories(doom_renderer_state_test PRIVATE
        ${SNESRECOMP_ROOT}/runner/src)
    if(NOT MSVC)
        target_link_libraries(doom_renderer_state_test PRIVATE m)
    endif()
    set(DOOM_TEST_ROM "" CACHE FILEPATH "Optional user-owned Doom USA ROM for renderer tests")
    if(DOOM_TEST_ROM)
        add_test(NAME doom_renderer_state COMMAND doom_renderer_state_test "${DOOM_TEST_ROM}")
    endif()

    add_executable(doom_renderer_replay_probe EXCLUDE_FROM_ALL
        tests/doom_renderer_replay_probe.c
        src/doom_editor_patch.c ${SNESRECOMP_ROOT}/runner/src/sha256.c
        src/doom_rotations.cpp
        ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_renderer_replay_probe PRIVATE
        ${SNESRECOMP_ROOT}/runner/src)
    target_compile_definitions(doom_renderer_replay_probe PRIVATE DOOM_REPLAY_PARALLEL=1)
    snesrecomp_target_sdl(doom_renderer_replay_probe)
    add_executable(doom_single_view_probe EXCLUDE_FROM_ALL
        tests/doom_renderer_replay_probe.c
        src/doom_editor_patch.c ${SNESRECOMP_ROOT}/runner/src/sha256.c
        src/doom_rotations.cpp ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_single_view_probe PRIVATE ${SNESRECOMP_ROOT}/runner/src)
    target_compile_definitions(doom_single_view_probe PRIVATE DOOM_REPLAY_PARALLEL=1 DOOM_SINGLE_VIEW_PROBE=1)
    snesrecomp_target_sdl(doom_single_view_probe)
    if(NOT MSVC)
        target_link_libraries(doom_single_view_probe PRIVATE m)
    endif()
    add_executable(doom_renderer_replay_reference_probe EXCLUDE_FROM_ALL
        tests/doom_renderer_replay_probe.c
        src/doom_editor_patch.c ${SNESRECOMP_ROOT}/runner/src/sha256.c
        src/doom_rotations.cpp ${SNESRECOMP_ROOT}/runner/src/snes/superfx.c)
    target_include_directories(doom_renderer_replay_reference_probe PRIVATE
        ${SNESRECOMP_ROOT}/runner/src)
    target_compile_definitions(doom_renderer_replay_reference_probe PRIVATE
        DOOM_REPLAY_PARALLEL=1 SUPERFX_REFERENCE_CACHE=1)
    snesrecomp_target_sdl(doom_renderer_replay_reference_probe)
    if(NOT MSVC)
        target_link_libraries(doom_renderer_replay_probe PRIVATE m)
    endif()
endif()

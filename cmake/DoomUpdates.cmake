option(DOOM_RELEASE_UPDATES "Enable stable GitHub release updates in the Windows launcher" ON)
set(DOOM_UPDATE_DEMO "" CACHE STRING "Offline simulation only, START or FINISH")
set(DOOM_UPDATE_DEMO_SHA256 "" CACHE STRING "Pinned SHA-256 of the simulation package")
if(NOT WIN32 OR NOT DOOM_RELEASE_UPDATES OR DOOM_SNESED_TEST OR DOOM_DIAGNOSTIC_BUILD OR DOOM_TOOLS_PREVIEW)
    return()
endif()

target_compile_features(DoomSNESRecomp PRIVATE cxx_std_17)
target_compile_definitions(DoomSNESRecomp PRIVATE DOOM_RELEASE_UPDATES=1)
target_sources(DoomSNESRecomp PRIVATE src/doom_update_package.cpp src/doom_update_install.cpp src/doom_update_windows.cpp)
set_property(SOURCE src/doom_update_windows.cpp APPEND PROPERTY
    COMPILE_DEFINITIONS DOOM_UPDATE_VERSION="${GAME_RELEASE_VERSION}")

if(DOOM_UPDATE_DEMO)
    if(DOOM_UPDATE_DEMO STREQUAL "START")
        string(LENGTH "${DOOM_UPDATE_DEMO_SHA256}" hash_length)
        if(NOT hash_length EQUAL 64 OR NOT DOOM_UPDATE_DEMO_SHA256 MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR "The offline starter requires a pinned local ZIP digest")
        endif()
        set_property(SOURCE src/doom_update_windows.cpp APPEND PROPERTY
            COMPILE_DEFINITIONS DOOM_UPDATE_DEMO_SHA256="${DOOM_UPDATE_DEMO_SHA256}")
    elseif(NOT DOOM_UPDATE_DEMO STREQUAL "FINISH")
        message(FATAL_ERROR "Unknown DOOM_UPDATE_DEMO mode")
    endif()
    set_property(SOURCE src/doom_update_windows.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS DOOM_UPDATE_DEMO_${DOOM_UPDATE_DEMO}=1)
else()
    target_sources(DoomSNESRecomp PRIVATE src/doom_update_http.cpp)
endif()

# Static libraries keep the updater portable. The offline demo never contains
# the GitHub client. Other Windows toolchains can use WinHTTP and system zlib.
if(MINGW AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT DOOM_UPDATE_DEMO)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(DOOM_UPDATE_CURL_ROOT "${CMAKE_BINARY_DIR}/_deps/doom-update-curl" CACHE PATH
        "Directory for verified curl-for-win build inputs, may be preseeded offline")
    execute_process(COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/prepare_windows_updates.py" "${DOOM_UPDATE_CURL_ROOT}"
        COMMAND_ERROR_IS_FATAL ANY)
    set_property(SOURCE src/doom_update_http.cpp APPEND PROPERTY COMPILE_DEFINITIONS DOOM_UPDATE_CURL=1)
    set_property(SOURCE src/doom_update_http.cpp src/doom_update_package.cpp APPEND PROPERTY
        INCLUDE_DIRECTORIES "${DOOM_UPDATE_CURL_ROOT}/include")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(_curl_script "${CMAKE_CURRENT_SOURCE_DIR}/cmake/doom_update_mingw.ld")
        target_link_options(DoomSNESRecomp PRIVATE "-Wl,-T,${_curl_script}")
        set_property(TARGET DoomSNESRecomp APPEND PROPERTY LINK_DEPENDS "${_curl_script}")
    endif()
    set(update_libs)
    foreach(dep curl ssl crypto ngtcp2_crypto_libressl nghttp2 nghttp3 ngtcp2 psl ssh2 brotlidec brotlicommon z zstd)
        list(APPEND update_libs "${DOOM_UPDATE_CURL_ROOT}/lib/lib${dep}.a")
    endforeach()
    target_link_libraries(DoomSNESRecomp PRIVATE "-Wl,--start-group" ${update_libs} "-Wl,--end-group"
        bcrypt crypt32 ws2_32 advapi32 wldap32 iphlpapi normaliz secur32)
    add_custom_command(TARGET DoomSNESRecomp POST_BUILD COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${DOOM_UPDATE_CURL_ROOT}/licenses" "$<TARGET_FILE_DIR:DoomSNESRecomp>/licenses/curl")
else()
    set(ZLIB_USE_STATIC_LIBS ON)
    if(MINGW AND NOT ZLIB_ROOT)
        # Native CMake outside the MSYS2 shell needs the compiler prefix.
        get_filename_component(_mingw_bin "${CMAKE_C_COMPILER}" DIRECTORY)
        get_filename_component(ZLIB_ROOT "${_mingw_bin}" DIRECTORY)
    endif()
    find_package(ZLIB REQUIRED)
    target_link_libraries(DoomSNESRecomp PRIVATE ZLIB::ZLIB)
    if(EXISTS "${ZLIB_ROOT}/share/licenses/zlib/LICENSE")
        add_custom_command(TARGET DoomSNESRecomp POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:DoomSNESRecomp>/licenses"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ZLIB_ROOT}/share/licenses/zlib/LICENSE"
                    "$<TARGET_FILE_DIR:DoomSNESRecomp>/licenses/zlib.txt")
    endif()
    if(NOT DOOM_UPDATE_DEMO)
        target_link_libraries(DoomSNESRecomp PRIVATE winhttp)
    endif()
endif()

if(BUILD_TESTING)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_executable(doom_update_verify tests/doom_update_verify.cpp src/doom_update_package.cpp
            "${SNESRECOMP_ROOT}/runner/src/sha256.c")
        target_compile_features(doom_update_verify PRIVATE cxx_std_17)
        # Public Windows builds include XBAND. Exercise that variant even
        # when this test runs from a developer's single-player build.
        target_compile_definitions(doom_update_verify PRIVATE DOOM_XBAND_EXPERIMENT=1)
        target_include_directories(doom_update_verify PRIVATE src "${SNESRECOMP_ROOT}/runner/src")
        if(update_libs)
            target_link_libraries(doom_update_verify PRIVATE "${DOOM_UPDATE_CURL_ROOT}/lib/libz.a")
        else()
            target_link_libraries(doom_update_verify PRIVATE ZLIB::ZLIB)
        endif()
        if(MINGW)
            target_link_options(doom_update_verify PRIVATE -static)
        endif()
        add_test(NAME doom_release_update COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_doom_update.py"
            "$<TARGET_FILE:doom_update_verify>" "${CMAKE_SIZEOF_VOID_P}")
    endif()
endif()


cmake_minimum_required(VERSION 3.24)
project(Aura LANGUAGES C CXX)

option(IMOQ_BUILD_GAME "Compile the game sources (game/)" OFF)
# Testing switches: the IMOQ_TEST_* variables, the debug options (--debug-strong, --debug-mode,
# --test-hook, --warp-to ...) and the Debug menu's Warp and Save anywhere. On for development and
# for the release's smoke test; tools/package.py and the web release turn it off for the builds
# that ship, where port/main.cpp drops them at start (docs/testing.md).
option(IMOQ_TEST_SWITCHES "Testing switches (IMOQ_TEST_* and the debug options); off in shipped builds" ON)
if(IMOQ_TEST_SWITCHES)
    add_compile_definitions(IMOQ_TEST_SWITCHES=1)
else()
    add_compile_definitions(IMOQ_TEST_SWITCHES=0)
endif()
set(IMOQ_HOST "sdl" CACHE STRING "Platform backend: sdl, headless or web (the browser build, docs/web.md)")
set_property(CACHE IMOQ_HOST PROPERTY STRINGS sdl headless web)
option(IMOQ_FETCH_SDL "Download SDL3 if find_package(SDL3) fails" ON)
if(NOT IMOQ_HOST MATCHES "^(sdl|headless|web)$" OR (IMOQ_HOST STREQUAL "web" AND NOT EMSCRIPTEN))
    message(FATAL_ERROR "Choose sdl, headless or web (Emscripten only) for IMOQ_HOST")
endif()

set(IMOQ_GAME "${CMAKE_CURRENT_SOURCE_DIR}/game")

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "Aura needs clang (Linux), native Windows clang (MSVC ABI), or llvm-mingw clang (Windows): "
        "the decomp's headers use GNU extensions and unsigned __int128.")
endif()
set(IMOQ_WEB OFF)
if(EMSCRIPTEN)
    set(IMOQ_WEB ON)
elseif(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Aura targets 64-bit hosts only")
endif()

set(IMOQ_MSVC_CLANG OFF)
if(WIN32 AND NOT MINGW)
    set(IMOQ_MSVC_CLANG ON)
    add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" processor)
if(IMOQ_WEB)
    add_compile_options(-msimd128 -pthread)
    add_link_options(-pthread)
elseif(processor MATCHES "^(aarch64|arm64)$")
    set(IMOQ_ARM64 ON)
    # Match signed byte arithmetic and x64 rounding.
    add_compile_options(-fsigned-char -ffp-contract=off)
elseif(processor MATCHES "^(amd64|x86_64|x64)$")
    add_compile_options(-march=x86-64-v2)
else()
    message(FATAL_ERROR "Aura requires x64 or ARM64, got ${CMAKE_SYSTEM_PROCESSOR}")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

if(ANDROID)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    include_directories(BEFORE "${CMAKE_CURRENT_SOURCE_DIR}/port/android/include") # (<execinfo.h>)
    if(IMOQ_HOST STREQUAL "sdl") # (headless: a program for adb shell)
        link_libraries(log)
        set(IMOQ_ANDROID_APP ON)
        add_compile_definitions(IMOQ_ANDROID_APP=1)
    endif()
endif()

if(MINGW)
    set(IMOQ_LINK_FLAGS -static)
endif()

set(IMOQ_SANITIZE "" CACHE STRING "Linux: build with these sanitizers (address,undefined) for testing")
option(IMOQ_CENSUS "Linux: a census build of the game's undefined behaviour (UBSan with vptr, no -fwrapv)" OFF)
option(IMOQ_CENSUS_WRAP "Wrap signed arithmetic in game code" OFF)
option(IMOQ_CENSUS_VPTR "With IMOQ_CENSUS: the vptr check (needs RTTI in the game)" ON)
if(IMOQ_CENSUS AND NOT WIN32)
    set(IMOQ_CENSUS_FLAGS -fsanitize=undefined -fno-omit-frame-pointer $<$<NOT:$<BOOL:${IMOQ_CENSUS_VPTR}>>:-fno-sanitize=vptr>)
    add_link_options(-fsanitize=undefined)
endif()
if(IMOQ_SANITIZE AND NOT WIN32)
    add_compile_options(-fsanitize=${IMOQ_SANITIZE} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${IMOQ_SANITIZE})
endif()

# Forward SDK headers without shadowing the host C library.
set(IMOQ_SDK_ANGLE "${CMAKE_BINARY_DIR}/sdk_angle")
file(GLOB IMOQ_GAME_HEADERS RELATIVE "${IMOQ_GAME}/include" CONFIGURE_DEPENDS "${IMOQ_GAME}/include/*.h")
set(IMOQ_HOST_LIBC_NAMES ctype.h locale.h math.h stdio.h stdlib.h string.h)
file(MAKE_DIRECTORY "${IMOQ_SDK_ANGLE}")
foreach(h ${IMOQ_GAME_HEADERS})
    if(NOT h IN_LIST IMOQ_HOST_LIBC_NAMES)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/port/include/${h}")
            set(target "${CMAKE_CURRENT_SOURCE_DIR}/port/include/${h}")
        else()
            set(target "${IMOQ_GAME}/include/${h}")
        endif()
        file(CONFIGURE OUTPUT "${IMOQ_SDK_ANGLE}/${h}" CONTENT "#include \"${target}\"\n")
    endif()
endforeach()
set(IMOQ_QUOTE_INCLUDES
    "SHELL:-iquote \"${CMAKE_CURRENT_SOURCE_DIR}/port/include\""
    "SHELL:-iquote \"${IMOQ_GAME}/include\""
    "SHELL:-iquote \"${IMOQ_GAME}/src\""
    "SHELL:-I \"${IMOQ_SDK_ANGLE}\""
    "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/port/include/ps2_renames.h\"")

# ---- PS2 replacement layer ----

set(IMOQ_MINIZ_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz")
if(EXISTS "${IMOQ_MINIZ_DIR}/miniz.c")
    set(IMOQ_MINIZ_SOURCES "${IMOQ_MINIZ_DIR}/miniz.c")
    set(IMOQ_MINIZ_INC_DIRS "${IMOQ_MINIZ_DIR}")
    if(EXISTS "${IMOQ_MINIZ_DIR}/miniz_tdef.c")
        list(APPEND IMOQ_MINIZ_SOURCES
            "${IMOQ_MINIZ_DIR}/miniz_tdef.c"
            "${IMOQ_MINIZ_DIR}/miniz_tinfl.c"
            "${IMOQ_MINIZ_DIR}/miniz_zip.c")
        set(IMOQ_MINIZ_GEN "${CMAKE_CURRENT_BINARY_DIR}/generated/miniz")
        file(MAKE_DIRECTORY "${IMOQ_MINIZ_GEN}")
        file(CONFIGURE OUTPUT "${IMOQ_MINIZ_GEN}/miniz_export.h" CONTENT "#pragma once\n#define MINIZ_EXPORT\n")
        list(APPEND IMOQ_MINIZ_INC_DIRS "${IMOQ_MINIZ_GEN}")
    endif()
    list(APPEND IMOQ_MINIZ_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/crc32_fast.c") # (its mz_crc32: eight bytes a step)
    add_library(imoq_miniz STATIC ${IMOQ_MINIZ_SOURCES})
    target_compile_definitions(imoq_miniz PRIVATE USE_EXTERNAL_MZCRC)
    target_include_directories(imoq_miniz SYSTEM PUBLIC ${IMOQ_MINIZ_INC_DIRS})
    target_compile_options(imoq_miniz PRIVATE -O2 -w)
    target_compile_definitions(imoq_miniz PUBLIC MINIZ_NO_STDIO MINIZ_NO_TIME IMOQ_HAVE_MINIZ=1)
elseif(IMOQ_BUILD_GAME)
    message(FATAL_ERROR "The game build needs miniz in third_party/miniz: run `git submodule update --init third_party/miniz`")
else()
    message(STATUS "No third_party/miniz (git submodule update --init): the asset tools are left out")
endif()

file(GLOB IMOQ_PS2_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/*.cpp")
if(NOT IMOQ_BUILD_GAME)
    list(REMOVE_ITEM IMOQ_PS2_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/exec_assets.cpp")
endif()
if(IMOQ_ARM64 OR IMOQ_WEB)
    list(REMOVE_ITEM IMOQ_PS2_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/x86_emit.cpp")
endif()

# The in-game changelog.
set(IMOQ_CHANGELOG "${CMAKE_CURRENT_SOURCE_DIR}/docs/changelog.md")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${IMOQ_CHANGELOG}")
file(READ "${IMOQ_CHANGELOG}" IMOQ_CHANGELOG_TEXT)
string(REPLACE "\\" "\\\\" IMOQ_CHANGELOG_TEXT "${IMOQ_CHANGELOG_TEXT}")
string(REPLACE "\"" "\\\"" IMOQ_CHANGELOG_TEXT "${IMOQ_CHANGELOG_TEXT}")
string(REPLACE "\n" "\\n\"\n    \"" IMOQ_CHANGELOG_TEXT "${IMOQ_CHANGELOG_TEXT}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/changelog_text.cpp"
    CONTENT "// Generated from docs/changelog.md (CMakeLists.txt).\nextern const char* const imoq_changelog_text = \"@IMOQ_CHANGELOG_TEXT@\";\n" @ONLY)
list(APPEND IMOQ_PS2_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/generated/changelog_text.cpp")
# The holiday decorations' models (tools/make_holiday_set.py), whole, for their full-size textures.
file(GLOB IMOQ_HOLIDAY_GLBS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/holiday/*.glb")
foreach(glb IN LISTS IMOQ_HOLIDAY_GLBS)
    get_filename_component(prop "${glb}" NAME_WE)
    set(IMOQ_HOLIDAY_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/holiday_${prop}.cpp")
    add_custom_command(OUTPUT "${IMOQ_HOLIDAY_CPP}"
        COMMAND "${CMAKE_COMMAND}" "-DIN=${glb}" "-DOUT=${IMOQ_HOLIDAY_CPP}" "-DNAME=imoq_holiday_${prop}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake"
        DEPENDS "${glb}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake" VERBATIM)
    list(APPEND IMOQ_PS2_SOURCES "${IMOQ_HOLIDAY_CPP}")
endforeach()

find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
function(embed_language_data name)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/generated/${name}.cpp")
    set(embed "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_languages.py")
    add_custom_command(OUTPUT "${output}"
        COMMAND Python3::Interpreter "${embed}" "${output}" ${ARGN}
        DEPENDS "${embed}" ${ARGN} VERBATIM)
endfunction()

list(APPEND IMOQ_PS2_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/settings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/desktop_options.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/graphics_options.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/config_file.cpp" # (imoq.ini, edited in place)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/discord.cpp" # (the player's status on Discord)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/https_get.cpp" # (a small file by the system's curl)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/mod_updates.cpp" # (mods' own update checks)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/mod_install.cpp" # (... and a new version put in place)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/mod_link.cpp" # (the website's Add to Aura: aura:// links)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/server_mods.cpp" # (a server's mods, for a player without them)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/sha256.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/render/scene_capture.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/render/interp.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/render/mesh_decode.cpp")

# Both UI and game fonts use ImGui's stb_truetype.
set(IMOQ_IMGUI_SUBMODULE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
if(EXISTS "${IMOQ_IMGUI_SUBMODULE}/imgui.cpp")
    set(imgui_SOURCE_DIR "${IMOQ_IMGUI_SUBMODULE}")
else()
    include(FetchContent)
    FetchContent_Declare(imgui
        URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP ON)
    FetchContent_MakeAvailable(imgui)
endif()

add_library(ps2rt STATIC ${IMOQ_PS2_SOURCES})
target_include_directories(ps2rt PRIVATE "${imgui_SOURCE_DIR}")
target_include_directories(ps2rt PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/port")
target_compile_options(ps2rt PRIVATE ${IMOQ_QUOTE_INCLUDES} -Wall -Wextra -Wno-unused-parameter)
# The GS/VU models run per pixel and per instruction; optimize them fully.
target_compile_options(ps2rt PRIVATE -O3)
find_package(Threads REQUIRED)
target_link_libraries(ps2rt PUBLIC Threads::Threads)
target_link_libraries(ps2rt PUBLIC imoq_loc)
if(WIN32)
    target_link_libraries(ps2rt PUBLIC ws2_32) # the test hook's PINE server (ps2/pine_server.cpp)
endif()
if(TARGET imoq_miniz)
    target_link_libraries(ps2rt PUBLIC imoq_miniz)
    if(NOT IMOQ_WEB)
        find_package(libdeflate CONFIG QUIET)
        if(TARGET libdeflate::libdeflate_static)
            target_link_libraries(ps2rt PRIVATE libdeflate::libdeflate_static)
            target_compile_definitions(ps2rt PRIVATE IMOQ_HAVE_LIBDEFLATE=1)
        endif()
    endif()
    # The asset tree (milestone 7): the decomp's tools/assets ported (port/assets/).
    file(GLOB IMOQ_ASSETS_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/assets/*.cpp")
    file(GLOB IMOQ_LANGUAGE_TEXT CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lang/*/game.json" "${CMAKE_CURRENT_SOURCE_DIR}/lang/*/ui.json")
    set(language_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(language_tool "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_language_tables.py")
    set(decomp "${CMAKE_CURRENT_SOURCE_DIR}/IMOQ_Decomp")
    if(NOT EXISTS "${decomp}/config/languages/discs.tsv")
        message(FATAL_ERROR "Missing language offsets. Run git submodule update --init IMOQ_Decomp")
    endif()
    file(GLOB language_inputs CONFIGURE_DEPENDS "${decomp}/config/languages/*.tsv" "${decomp}/include/source/*_text.inc"
        "${decomp}/src/source/*.cpp" "${IMOQ_GAME}/include/source/*_registry.inc" "${IMOQ_GAME}/include/source/*_text.inc" "${IMOQ_GAME}/src/source/*.cpp")
    foreach(id pal french german italian spanish jp kr)
        list(APPEND language_indexes "${language_dir}/${id}/index.json")
    endforeach()
    add_custom_command(OUTPUT ${language_indexes} "${language_dir}/language_codecs.inc"
        COMMAND Python3::Interpreter "${language_tool}" --index "${language_dir}"
        COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_language_codecs.py" "${language_dir}/language_codecs.inc"
        DEPENDS "${language_tool}" tools/gen_language_codecs.py tools/language_words.tsv ${language_inputs}
            "${decomp}/include/source/namemsg.h" "${decomp}/config/language_credits.tsv" "${decomp}/tools/build_languages.py" "${decomp}/tools/discs.py" VERBATIM)
    list(APPEND IMOQ_LANGUAGE_TEXT ${language_indexes})
    target_include_directories(ps2rt PRIVATE "${language_dir}")
    embed_language_data(language_text ${IMOQ_LANGUAGE_TEXT})
    target_sources(ps2rt PRIVATE ${IMOQ_ASSETS_SOURCES} "${CMAKE_CURRENT_BINARY_DIR}/generated/language_text.cpp")
    target_compile_definitions(ps2rt PUBLIC IMOQ_HAVE_ASSETS=1)
endif()

target_link_libraries(ps2rt PUBLIC ${CMAKE_DL_LIBS}) # the GS backend library is loaded at run time

# ---- online sessions (docs/online.md) ----

# The port's own text's translations (port/loc/loc.cpp, docs/translations.md): the lookups, filled
# at start-up by port/ps2/loc_load.cpp
embed_language_data(unifont "${CMAKE_CURRENT_SOURCE_DIR}/third_party/unifont_jp.otf")
add_library(imoq_loc STATIC "${CMAKE_CURRENT_SOURCE_DIR}/port/loc/loc.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/unifont.cpp")
target_include_directories(imoq_loc PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/port")
target_link_libraries(imoq_loc PUBLIC Threads::Threads)

add_library(imoq_net STATIC "${CMAKE_CURRENT_SOURCE_DIR}/port/net/net.cpp")
target_link_libraries(imoq_net PUBLIC imoq_loc)
target_include_directories(imoq_net PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/port")
target_compile_options(imoq_net PRIVATE -Wall -Wextra)
target_link_libraries(imoq_net PUBLIC Threads::Threads)
# The commit, checked when games and servers meet (cmake/version.cmake: looked at every build)
set(IMOQ_VERSION_DIR "${CMAKE_BINARY_DIR}/generated")
add_custom_target(imoq_version
    COMMAND "${CMAKE_COMMAND}" "-DSRC=${CMAKE_CURRENT_SOURCE_DIR}" "-DOUT=${IMOQ_VERSION_DIR}/imoq_version.h"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.cmake"
    BYPRODUCTS "${IMOQ_VERSION_DIR}/imoq_version.h")
add_dependencies(imoq_net imoq_version)
target_include_directories(imoq_net PRIVATE "${IMOQ_VERSION_DIR}")
if(EMSCRIPTEN)
    target_link_options(imoq_net PUBLIC -lwebsocket.js) # (the browser's WebSocket in place of UDP: net.cpp)
endif()
if(WIN32)
    target_link_libraries(imoq_net PUBLIC ws2_32)
endif()
# Lua UI mods.
set(IMOQ_LUA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua")
if(EXISTS "${IMOQ_LUA_DIR}/lua.h")
    file(GLOB IMOQ_LUA_SOURCES "${IMOQ_LUA_DIR}/*.c")
    list(FILTER IMOQ_LUA_SOURCES EXCLUDE REGEX "/(lua|luac|onelua|ltests)\\.c$")
    add_library(imoq_lua STATIC ${IMOQ_LUA_SOURCES})
    target_include_directories(imoq_lua SYSTEM PUBLIC "${IMOQ_LUA_DIR}")
    target_compile_options(imoq_lua PRIVATE -O2 -w)
    target_compile_definitions(imoq_lua PUBLIC IMOQ_HAVE_LUA=1)
else()
    message(STATUS "No third_party/lua (git submodule update --init third_party/lua): no UI mods")
endif()

# Texture packs from a dump and an upscaler (tools/make_texture_pack.sh).
if(TARGET imoq_miniz)
    add_executable(imoq_texpack tools/texpack/texpack.cpp port/ps2/png.cpp port/ps2/inflate.cpp)
    target_include_directories(imoq_texpack PRIVATE port)
    target_link_libraries(imoq_texpack PRIVATE imoq_miniz Threads::Threads)
    target_compile_options(imoq_texpack PRIVATE -Wall -Wextra)
    target_link_options(imoq_texpack PRIVATE ${IMOQ_LINK_FLAGS})
endif()
add_executable(net_test "${CMAKE_CURRENT_SOURCE_DIR}/tools/net_test/net_test.cpp")
target_link_libraries(net_test PRIVATE imoq_net)
target_link_options(net_test PRIVATE ${IMOQ_LINK_FLAGS})

# Movie decoder library: FFmpeg's MPEG-2 decoder (LGPL) behind the C API of port/mpeg/mpg_api.h,
# built as imoq_mpeg.dll / libimoq_mpeg.so next to the executable and loaded at run time by
# port/ps2/libmpeg.cpp. Needs FFmpeg built by tools/build_ffmpeg.sh; without it movies are skipped.
if(WIN32)
    set(IMOQ_FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg-build/windows")
else()
    set(IMOQ_FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg-build/linux")
endif()
if(ANDROID)
    set(IMOQ_FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg-build/android")
elseif(IMOQ_ARM64)
    string(APPEND IMOQ_FFMPEG_DIR "-arm64")
endif()
option(IMOQ_FFMPEG "Use FFmpeg from tools/build_ffmpeg.sh for movies" ON)
if(IMOQ_FFMPEG AND NOT IMOQ_WEB AND NOT IMOQ_MSVC_CLANG AND EXISTS "${IMOQ_FFMPEG_DIR}/lib/libavcodec.a")
    add_library(imoq_mpeg SHARED "${CMAKE_CURRENT_SOURCE_DIR}/port/mpeg/mpeg_decoder.cpp")
    target_include_directories(imoq_mpeg PRIVATE "${IMOQ_FFMPEG_DIR}/include")
    if(EXISTS "${IMOQ_FFMPEG_DIR}/lib/libavformat.a")
        # The movie player's build (tools/build_ffmpeg.sh now): containers, more decoders, resampling.
        target_compile_definitions(imoq_mpeg PRIVATE IMOQ_MPEG_PLAYER=1)
        target_link_libraries(imoq_mpeg PRIVATE "${IMOQ_FFMPEG_DIR}/lib/libavformat.a" "${IMOQ_FFMPEG_DIR}/lib/libavcodec.a"
            "${IMOQ_FFMPEG_DIR}/lib/libswresample.a" "${IMOQ_FFMPEG_DIR}/lib/libavutil.a")
    else()
        target_link_libraries(imoq_mpeg PRIVATE "${IMOQ_FFMPEG_DIR}/lib/libavcodec.a" "${IMOQ_FFMPEG_DIR}/lib/libavutil.a")
    endif()
    set_target_properties(imoq_mpeg PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    if(WIN32)
        set_target_properties(imoq_mpeg PROPERTIES PREFIX "")
        target_link_libraries(imoq_mpeg PRIVATE bcrypt) # libavutil's random seed
        target_link_options(imoq_mpeg PRIVATE -static)
    else()
        target_link_libraries(imoq_mpeg PRIVATE m Threads::Threads)
        target_link_options(imoq_mpeg PRIVATE -Wl,--exclude-libs,ALL -Wl,-Bsymbolic)
    endif()
    target_compile_options(imoq_mpeg PRIVATE -O2)
else()
    message(STATUS "Movies disabled (see tools/build_ffmpeg.sh)")
endif()

# The optional GS renderer is loaded at runtime.
set(IMOQ_PARALLEL_GS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/parallel-gs")
if(NOT IMOQ_WEB AND NOT ANDROID AND EXISTS "${IMOQ_PARALLEL_GS_DIR}/gs/gs_interface.hpp")
    option(IMOQ_PARALLEL_GS "Build the paraLLEl-GS backend library" ON)
else()
    set(IMOQ_PARALLEL_GS OFF)
endif()
if(IMOQ_PARALLEL_GS)
    set(PARALLEL_GS_STANDALONE ON CACHE BOOL "" FORCE)
    function(imoq_add_parallel_gs)
        set(GRANITE_POSITION_INDEPENDENT ON)
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        add_subdirectory("${IMOQ_PARALLEL_GS_DIR}" parallel-gs EXCLUDE_FROM_ALL)
    endfunction()
    imoq_add_parallel_gs()
    add_library(parallel_gs SHARED "${CMAKE_CURRENT_SOURCE_DIR}/port/gs_parallel/gs_parallel.cpp")
    set_target_properties(parallel_gs PROPERTIES POSITION_INDEPENDENT_CODE ON PREFIX "lib"
        CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    if(WIN32)
        set_target_properties(parallel_gs PROPERTIES PREFIX "")
        if(NOT IMOQ_MSVC_CLANG)
            # Its own copy of libc++ and the unwinder, so the DLL needs nothing beside it.
            target_link_options(parallel_gs PRIVATE -static)
        endif()
    else()
        target_link_options(parallel_gs PRIVATE -Wl,--exclude-libs,ALL) # export only the C API
    endif()
    target_link_libraries(parallel_gs PRIVATE parallel-gs)
    target_compile_options(parallel_gs PRIVATE -O2)
endif()

# ---- host backend ----

# Offline VU1 interpreter benchmark and checker (tools/vu_bench/vu_bench.cpp).
add_executable(vu_bench EXCLUDE_FROM_ALL "${CMAKE_CURRENT_SOURCE_DIR}/tools/vu_bench/vu_bench.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/vu.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/perf.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/profile.cpp")
if(NOT IMOQ_ARM64 AND NOT IMOQ_WEB)
    target_sources(vu_bench PRIVATE port/ps2/x86_emit.cpp)
endif()
target_include_directories(vu_bench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port")
target_compile_options(vu_bench PRIVATE -O3)
target_link_options(vu_bench PRIVATE ${IMOQ_LINK_FLAGS})

# Offline check of the sound emulation (tools/audio_test/audio_test.cpp).
add_executable(audio_test EXCLUDE_FROM_ALL "${CMAKE_CURRENT_SOURCE_DIR}/tools/audio_test/audio_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/audio.cpp")
target_include_directories(audio_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port")
target_compile_options(audio_test PRIVATE -O2)
target_link_options(audio_test PRIVATE ${IMOQ_LINK_FLAGS})


# ---- SDL3 + Native Vulkan Renderer (Volk + VMA + Slang) ----

# Legacy SDL_GPU prototype (deprecated by Native Vulkan; kept off by default).
find_program(IMOQ_GLSLANG glslangValidator)
option(IMOQ_GPU "Build the legacy SDL_GPU renderer (deprecated by IMOQ_VULKAN)" OFF)
if(IMOQ_GPU AND NOT IMOQ_GLSLANG)
    message(STATUS "glslangValidator not found: the legacy SDL_GPU renderer is left out")
    set(IMOQ_GPU OFF)
endif()

# Native PC Vulkan renderer with Slang shaders (built for both sdl and headless hosts when slangc is available).
set(IMOQ_VULKAN_SDK_BIN_HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
if(WIN32)
    file(GLOB _imoq_vksdk_bins LIST_DIRECTORIES true "C:/VulkanSDK/*/Bin")
    list(REVERSE _imoq_vksdk_bins)
    list(APPEND IMOQ_VULKAN_SDK_BIN_HINTS ${_imoq_vksdk_bins})
endif()
find_program(IMOQ_SLANGC slangc HINTS ${IMOQ_VULKAN_SDK_BIN_HINTS})
option(IMOQ_VULKAN "Build the Native PC Vulkan renderer (needs slangc + Vulkan/Volk/VMA headers)" ON)
if(IMOQ_VULKAN AND NOT IMOQ_SLANGC)
    message(STATUS "slangc not found: Native Vulkan renderer is left out")
    set(IMOQ_VULKAN OFF)
endif()
if(IMOQ_HOST STREQUAL "sdl" OR IMOQ_GPU)
    set(IMOQ_SDL_SUBMODULE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/SDL")
    if(NOT WIN32)
        set(SDL_X11_XSCRNSAVER OFF CACHE BOOL "" FORCE)
        set(SDL_X11_XTEST OFF CACHE BOOL "" FORCE)
    endif()
    if(EXISTS "${IMOQ_SDL_SUBMODULE}/CMakeLists.txt")
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_TESTS OFF CACHE BOOL "" FORCE)
        set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
        add_subdirectory("${IMOQ_SDL_SUBMODULE}" "${CMAKE_CURRENT_BINARY_DIR}/third_party/SDL" EXCLUDE_FROM_ALL)
        set(sdl3_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/third_party/SDL")
        set(IMOQ_SDL_BUILT_STATIC ON)
    else()
        find_package(SDL3 CONFIG QUIET)
        if(NOT SDL3_FOUND)
            if(NOT IMOQ_FETCH_SDL)
                message(FATAL_ERROR "SDL3 not found; run `git submodule update --init third_party/SDL`, install SDL3, set SDL3_DIR, or enable IMOQ_FETCH_SDL")
            endif()
            include(FetchContent)
            set(SDL_SHARED OFF CACHE BOOL "" FORCE)
            set(SDL_STATIC ON CACHE BOOL "" FORCE)
            set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
            FetchContent_Declare(SDL3
                URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
                DOWNLOAD_EXTRACT_TIMESTAMP ON)
            FetchContent_MakeAvailable(SDL3)
            set(IMOQ_SDL_BUILT_STATIC ON)
        endif()
    endif()
    # SDL builds the audio backends whose development files it finds (Linux: PulseAudio, which
    # WSLg's sound uses, PipeWire, ALSA); with none it has only its dummy and disk drivers,
    # and the game plays to nowhere.
    if(IMOQ_SDL_BUILT_STATIC AND NOT WIN32 AND NOT ANDROID)
        file(GLOB_RECURSE IMOQ_SDL_CONFIG "${sdl3_BINARY_DIR}/SDL_build_config.h")
        if(IMOQ_SDL_CONFIG)
            list(GET IMOQ_SDL_CONFIG 0 IMOQ_SDL_CONFIG)
            file(STRINGS "${IMOQ_SDL_CONFIG}" IMOQ_SDL_AUDIO REGEX "define SDL_AUDIO_DRIVER_(PULSEAUDIO|PIPEWIRE|ALSA|JACK|SNDIO|OSS) ")
            if(NOT IMOQ_SDL_AUDIO)
                message(WARNING "SDL was built without an audio backend: no sound. Install libpulse-dev, "
                                "libpipewire-0.3-dev or libasound2-dev and configure a fresh build directory.")
            endif()
        endif()
    endif()
endif()
if(IMOQ_GPU)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(IMOQ_SHADER_OUT "${CMAKE_CURRENT_BINARY_DIR}/generated/shaders")
    file(MAKE_DIRECTORY "${IMOQ_SHADER_OUT}")
    set(IMOQ_SHADER_HEADERS)
    # port/ps2/shaders/<name>.<stage> -> generated/shaders/<name>_<stage>.h, array k<Name>_<stage>
    foreach(shader gs.vert gs.frag fullscreen.vert depth_from_color.frag color_from_depth.frag display.frag ambient.frag)
        string(REPLACE "." "_" base "${shader}")
        string(SUBSTRING "${base}" 0 1 first)
        string(TOUPPER "${first}" first)
        string(SUBSTRING "${base}" 1 -1 rest)
        set(src "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/shaders/${shader}")
        set(spv "${IMOQ_SHADER_OUT}/${base}.spv")
        set(hdr "${IMOQ_SHADER_OUT}/${base}.h")
        add_custom_command(OUTPUT "${hdr}"
            COMMAND "${IMOQ_GLSLANG}" -V --target-env vulkan1.0 "${src}" -o "${spv}"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_spirv.py" "${spv}" "${hdr}" "k${first}${rest}"
            DEPENDS "${src}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_spirv.py"
            COMMENT "Compiling shader ${shader}")
        list(APPEND IMOQ_SHADER_HEADERS "${hdr}")
    endforeach()
    add_custom_target(imoq_shaders DEPENDS ${IMOQ_SHADER_HEADERS})
    add_dependencies(ps2rt imoq_shaders)
    target_include_directories(ps2rt PRIVATE "${IMOQ_SHADER_OUT}")
    target_compile_definitions(ps2rt PRIVATE IMOQ_GPU=1)
    target_link_libraries(ps2rt PUBLIC SDL3::SDL3)
endif()

add_library(imoq_host STATIC "${CMAKE_CURRENT_SOURCE_DIR}/port/host/host_${IMOQ_HOST}.cpp")
target_link_libraries(imoq_host PUBLIC ps2rt)

# file:entry:stage[:variant]. Vulkan also builds an FP32 fallback for each fast shader.
set(IMOQ_SLANG_SPECS
    "fullscreen:vs_main:vertex"
    "present:fs_main:fragment"
    "ambient:fs_downsample:fragment"
    "ambient:fs_blur:fragment"
    "mesh:vs_static:vertex"
    "mesh:vs_skinned:vertex"
    "mesh:fs_main:fragment:fast"
    "ui:vs_main:vertex"
    "ui:fs_main:fragment:fast"
    "shadow:vs_volume:vertex"
    "shadow:fs_volume:fragment"
    "post_fx:fs_shadow:fragment"
    "dof:fs_coc_down:fragment:fast"
    "dof:fs_bokeh:fragment"
    "dof:fs_paint:fragment"
    "dof:fs_composite:fragment"
    "post_fx:fs_reflex:fragment:fast"
    "post_fx:fs_noise:fragment"
    "post_fx:fs_invert:fragment")

function(imoq_compile_shaders format output)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(shaders "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/shaders")
    set(embed "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_${format}.py")
    if(format STREQUAL "wgsl")
        set(prefix Wg)
        set(shader_target imoq_wgsl_shaders)
        set(extension wgsl)
        set(options -DIMOQ_WGSL)
        # Check input locations against the WebGPU vertex layouts.
        set(inputs_ui_vs_main "pos=0,uvBounds=1,uv=2,color=3")
        set(inputs_mesh_vs_static "pos=0,normal=1,color=2,uv=3")
        set(inputs_shadow_vs_volume "pos=0,extrude=1")
    else()
        set(prefix Vk)
        set(shader_target imoq_vk_shaders)
        set(extension spv)
        set(options -emit-spirv-directly -O3 -fvk-use-scalar-layout)
        list(APPEND IMOQ_SLANG_SPECS
            "mesh:fs_depth:fragment:fp32" "ui:fs_depth:fragment:fp32" "lighting:fs_depth:fragment:fast"
            "lighting:fs_cutout_depth:fragment" "lighting:fs_shadow_depth:fragment"
            "post_fx:fs_restore:fragment" "grass_cull:cs_cull_grass:compute:fast"
            "grass:vs_main:vertex:fast" "grass:fs_main:fragment:fast"
            "lighting:vs_static:vertex:fast" "lighting:vs_skinned:vertex:fast" "lighting:fs_main:fragment:fast"
            "lighting:vs_sun:vertex" "lighting:vs_sun_skinned:vertex" "lighting:vs_sun_dynamic:vertex" "lighting:fs_sun_cutout:fragment"
            "lighting_compute:cs_bake_surfels:compute" "lighting_compute:cs_bake_probes:compute"
            "lighting_compute:cs_relight_surfels:compute:fast" "lighting_compute:cs_bounce_surfels:compute:fast" "lighting_compute:cs_gather_probes:compute:fast"
            "lighting_compute:cs_bake_shafts:compute"
            "volumetrics:fs_hiz_down:fragment" "volumetrics:fs_ssilvb:fragment:fast" "volumetrics:fs_godrays:fragment:fast"
            "volumetrics:fs_bilateral:fragment:fast"
            "bloom:fs_prefilter:fragment:fast" "bloom:fs_down:fragment:fast" "bloom:fs_up:fragment:fast"
            "uber_post:fs_uber_post:fragment:fast")
        set(portable_variants ${IMOQ_SLANG_SPECS})
        list(FILTER portable_variants INCLUDE REGEX ":fast$")
        list(TRANSFORM portable_variants REPLACE ":fast$" ":fp32")
        list(APPEND IMOQ_SLANG_SPECS ${portable_variants}
            "lighting_compute:cs_bake_probes:compute:wide" "lighting_compute:cs_gather_probes:compute:wide")
    endif()

    file(MAKE_DIRECTORY "${output}")
    string(TOLOWER "${prefix}" file_prefix)
    set(headers)
    set(includes "")
    foreach(spec IN LISTS IMOQ_SLANG_SPECS)
        string(REPLACE ":" ";" parts "${spec}")
        list(POP_FRONT parts file entry stage)
        set(name "${file}_${entry}")
        set(precision)
        if(format STREQUAL "spirv" AND parts STREQUAL "fast")
            set(precision -profile spirv_1_3 -capability spvImageGatherExtended+spvGroupNonUniform+spvGroupNonUniformBallot+spvGroupNonUniformArithmetic)
        elseif(format STREQUAL "spirv")
            set(precision -profile spirv_1_0 -capability spvImageGatherExtended)
            if(parts)
                string(APPEND name "_${parts}")
                list(APPEND precision -DIMOQ_FP32 -DIMOQ_NO_SUBGROUP)
            endif()
            if(parts STREQUAL "wide")
                list(APPEND precision -DIMOQ_WIDE_PROBES)
            endif()
        endif()
        set(src "${shaders}/${file}.slang")
        set(stem "${file_prefix}_${name}")
        set(binary "${output}/${stem}.${extension}")
        set(header "${output}/${stem}.h")
        set(check)
        if(DEFINED inputs_${name})
            set(check --inputs "${inputs_${name}}")
        endif()
        add_custom_command(OUTPUT "${binary}" "${header}"
            COMMAND "${IMOQ_SLANGC}" "${src}" -target "${format}" ${options} ${precision} -matrix-layout-column-major
                    -entry "${entry}" -stage "${stage}" -depfile "${binary}.d" -o "${binary}"
            COMMAND "${Python3_EXECUTABLE}" "${embed}" "${binary}" "${header}" "k${prefix}_${name}" ${check}
            DEPENDS "${src}" "${embed}"
            DEPFILE "${binary}.d"
            COMMENT "Compiling ${name} to ${format}" VERBATIM)
        list(APPEND headers "${header}")
        string(APPEND includes "#include \"${stem}.h\"\n")
    endforeach()
    file(GENERATE OUTPUT "${output}/${file_prefix}_shaders.h" CONTENT "${includes}")
    add_custom_target(${shader_target} DEPENDS ${headers})
endfunction()

if(IMOQ_VULKAN)
    set(IMOQ_VK_INC_DIRS)
    if(DEFINED ENV{VULKAN_SDK})
        find_path(IMOQ_VK_SDK_INCLUDE vulkan/vulkan.h PATHS "$ENV{VULKAN_SDK}/Include" "$ENV{VULKAN_SDK}/include"
            NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH NO_CACHE)
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/Vulkan-Headers/include/vulkan/vulkan.h"
        AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/volk/volk.h"
        AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/VulkanMemoryAllocator/include/vk_mem_alloc.h")
        list(APPEND IMOQ_VK_INC_DIRS
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/Vulkan-Headers/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/volk"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/VulkanMemoryAllocator/include")
        message(STATUS "Native Vulkan headers: third_party submodules (slangc: ${IMOQ_SLANGC})")
    elseif(IMOQ_VK_SDK_INCLUDE)
        list(APPEND IMOQ_VK_INC_DIRS "${IMOQ_VK_SDK_INCLUDE}" "${IMOQ_VK_SDK_INCLUDE}/Volk" "${IMOQ_VK_SDK_INCLUDE}/vma")
        message(STATUS "Native Vulkan headers: ${IMOQ_VK_SDK_INCLUDE} (slangc: ${IMOQ_SLANGC})")
    else()
        include(FetchContent)
        FetchContent_Declare(vulkan_headers URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.4.371.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
        FetchContent_Declare(volk URL https://github.com/zeux/volk/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
        FetchContent_Declare(vma URL https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator/archive/refs/tags/v3.5.0.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
        FetchContent_MakeAvailable(vulkan_headers volk vma)
        list(APPEND IMOQ_VK_INC_DIRS "${vulkan_headers_SOURCE_DIR}/include" "${volk_SOURCE_DIR}" "${vma_SOURCE_DIR}/include")
    endif()

    set(IMOQ_VK_SHADER_OUT "${CMAKE_CURRENT_BINARY_DIR}/generated/vk_shaders")
    imoq_compile_shaders(spirv "${IMOQ_VK_SHADER_OUT}")

    add_library(imoq_vk STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_deps.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_context.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_swapchain.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_staging.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_assets.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/render/visibility.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_lighting.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_scene.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_renderer.cpp")
    target_sources(ps2rt PRIVATE port/render/grass.cpp)
    add_dependencies(imoq_vk imoq_vk_shaders)
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_deps.cpp" PROPERTIES COMPILE_OPTIONS "-w")
    target_include_directories(imoq_vk PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/port" "${IMOQ_VK_SHADER_OUT}")
    target_include_directories(imoq_vk SYSTEM PUBLIC ${IMOQ_VK_INC_DIRS})
    target_compile_definitions(imoq_vk PUBLIC IMOQ_VULKAN=1 VK_NO_PROTOTYPES)
    set_property(SOURCE port/host/graphics_options.cpp port/render/scene_capture.cpp APPEND PROPERTY COMPILE_DEFINITIONS IMOQ_VULKAN=1)
    target_link_libraries(imoq_vk PUBLIC ps2rt)
    if(IMOQ_HOST STREQUAL "sdl")
        target_compile_definitions(imoq_vk PUBLIC IMOQ_VK_SDL=1)
        target_link_libraries(imoq_vk PUBLIC SDL3::SDL3)
    endif()
    target_compile_options(imoq_vk PRIVATE -O2)
    target_link_libraries(imoq_host PUBLIC imoq_vk)
endif()

if(IMOQ_HOST STREQUAL "sdl")
    target_link_libraries(imoq_host PRIVATE SDL3::SDL3)

    # Dear ImGui for the debug overlay & Graphics/HUD UI (Vulkan + SDL3 renderer backends).
    set(IMOQ_IMGUI_SOURCES
        "${imgui_SOURCE_DIR}/imgui.cpp" "${imgui_SOURCE_DIR}/imgui_draw.cpp" "${imgui_SOURCE_DIR}/imgui_tables.cpp"
        "${imgui_SOURCE_DIR}/imgui_widgets.cpp" "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
        "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp" "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp")
    if(IMOQ_VULKAN)
        list(APPEND IMOQ_IMGUI_SOURCES "${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp")
    endif()
    add_library(imgui STATIC ${IMOQ_IMGUI_SOURCES})
    target_include_directories(imgui PUBLIC "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
    target_link_libraries(imgui PUBLIC SDL3::SDL3)
    if(IMOQ_VULKAN)
        target_include_directories(imgui SYSTEM PUBLIC ${IMOQ_VK_INC_DIRS})
        target_compile_definitions(imgui PUBLIC IMGUI_IMPL_VULKAN_USE_VOLK VK_NO_PROTOTYPES)
    endif()
    target_sources(imoq_host PRIVATE port/host/overlay_game.cpp "${CMAKE_CURRENT_SOURCE_DIR}/port/host/debug_overlay.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/overlay_online.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/host/input.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/touch.cpp" port/host/software_keyboard.cpp)
    target_link_libraries(imoq_host PRIVATE imgui)
    if(WIN32)
        target_link_libraries(imoq_host PRIVATE psapi)
    endif()
endif()

# ---- game ----

if(IMOQ_ANDROID_APP)
    # The app's library (port/android, tools/build_android.py): SDL's activity calls its SDL_main.
    add_library(imoq SHARED "${CMAKE_CURRENT_SOURCE_DIR}/port/android/android.cpp")
    set_target_properties(imoq PROPERTIES OUTPUT_NAME main)
    target_link_options(imoq PRIVATE "-Wl,--version-script,${CMAKE_CURRENT_SOURCE_DIR}/port/android/exports.map" -Wl,-Bsymbolic -Wl,-u,JNI_OnLoad)
    set_property(TARGET imoq APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/android/exports.map")
    target_link_libraries(imoq PRIVATE SDL3::SDL3)
else()
    add_executable(imoq)
endif()
target_sources(imoq PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/crash.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/profile.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/writable_rodata.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/net/online.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/desktop_world.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/desktop_updates.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/own_server.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/updater.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/net/looks.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/games.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/net/archipelago.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/net/tls.cpp")
target_link_libraries(imoq PRIVATE imoq_host ps2rt imoq_net)
if(WIN32)
    target_link_libraries(imoq PRIVATE secur32) # Archipelago's wss:// (port/net/tls.cpp: SChannel)
endif()
# The in-game updater's default source (port/host/updater.cpp; imoq.ini's update-url wins): the
# project's site unless the build says otherwise (IMOQ_UPDATE_URL).
set(IMOQ_UPDATE_URL "$ENV{IMOQ_UPDATE_URL}" CACHE STRING "The in-game updater's default update.json URL (empty: the project's site)")
if(IMOQ_UPDATE_URL)
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/port/host/updater.cpp" PROPERTIES COMPILE_DEFINITIONS "IMOQ_UPDATE_URL=\"${IMOQ_UPDATE_URL}\"")
endif()
if(WIN32)
    target_link_libraries(imoq PRIVATE winmm) # timeBeginPeriod
endif()
target_link_options(imoq PRIVATE ${IMOQ_LINK_FLAGS})
if(IMOQ_WEB)
    # What reports its errors by exceptions (the assets: mods, the glTF import, the game data's
    # build; cdvd's overlay; main's setup) catches them as natively: Emscripten's exceptions in those
    # files only (JavaScript-based, which the fibers' Asyncify allows; wasm exceptions it doesn't),
    # the rest left without, as their speed matters. Without, a throw stops the game.
    file(GLOB IMOQ_WEB_EH_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/port/assets/*.cpp")
    list(APPEND IMOQ_WEB_EH_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/generated/language_text.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/cdvd.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/main.cpp")
    set_property(SOURCE ${IMOQ_WEB_EH_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -fexceptions)
    target_link_options(imoq PRIVATE -fexceptions)
    # docs/web.md. The game's threads are fibers (Asyncify, port/ps2/fiber.cpp); main() runs on a
    # pthread, so the host threads' file access (proxied to the runtime's main thread) never waits on
    # a busy main thread.
    target_link_options(imoq PRIVATE -sPROXY_TO_PTHREAD -sASYNCIFY
        -sASYNCIFY_STACK_SIZE=65536 -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=512MB -sMAXIMUM_MEMORY=4GB
        -sSTACK_SIZE=4MB -sDEFAULT_PTHREAD_STACK_SIZE=2MB -sPTHREAD_POOL_SIZE=64)
    if(IMOQ_HOST STREQUAL "web")
        # Stage 2: in a browser. The runtime's main thread is a dedicated worker (port/web/boot.js),
        # where WORKERFS reads the player's base.zip a slice at a time (FileReaderSync) and IDBFS
        # keeps the memory card; the page (port/web/index.html) shows the frames and sends the keys
        # through the memory both share (host_web.cpp).
        target_link_options(imoq PRIVATE -sENVIRONMENT=web,worker -lworkerfs.js -lidbfs.js -sFORCE_FILESYSTEM
            "-sEXPORTED_FUNCTIONS=_main,_free,_imoq_web_shared,_imoq_web_gpu_init,_imoq_web_render_tick,_imoq_web_canvas_size" "-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=$UTF8ToString"
            "SHELL:--js-library ${CMAKE_CURRENT_SOURCE_DIR}/port/web/imoq_web_lib.js")
        set_property(TARGET imoq APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/web/imoq_web_lib.js")
        # Stage 3: the WebGPU renderer (port/web/wgpu_renderer.cpp) on Emdawnwebgpu, Dawn's webgpu.h
        # for Emscripten (tools/fetch_emdawnwebgpu.sh), with the Slang shaders as WGSL.
        if(IMOQ_SLANGC)
            set(IMOQ_WGSL_OUT "${CMAKE_CURRENT_BINARY_DIR}/generated/wgsl")
            imoq_compile_shaders(wgsl "${IMOQ_WGSL_OUT}")
            target_sources(imoq_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/web/wgpu_renderer.cpp")
            add_dependencies(imoq_host imoq_wgsl_shaders)
            target_include_directories(imoq_host PRIVATE "${IMOQ_WGSL_OUT}")
            target_compile_definitions(imoq_host PRIVATE IMOQ_WEBGPU=1)
            target_compile_options(imoq_host PRIVATE --use-port=emdawnwebgpu)
            target_link_options(imoq PRIVATE --use-port=emdawnwebgpu)
            # UI mods (docs/ui-mods.md) on the web: Dear ImGui drawn by the WebGPU renderer, in place
            # of the native overlay (port/web/web_overlay.cpp; port/web/sdl_shim for the SDL names
            # the shared code takes).
            if(TARGET imoq_lua AND TARGET imoq_miniz AND EXISTS "${imgui_SOURCE_DIR}/imgui.cpp")
                add_library(imgui STATIC "${imgui_SOURCE_DIR}/imgui.cpp" "${imgui_SOURCE_DIR}/imgui_draw.cpp"
                    "${imgui_SOURCE_DIR}/imgui_tables.cpp" "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
                    "${imgui_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp")
                target_include_directories(imgui PUBLIC "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
                target_compile_definitions(imgui PUBLIC IMGUI_IMPL_WEBGPU_BACKEND_DAWN)
                target_compile_options(imgui PRIVATE --use-port=emdawnwebgpu -O2)
                target_include_directories(imoq_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/web/sdl_shim")
                target_sources(imoq_host PRIVATE port/host/overlay_game.cpp port/web/web_overlay.cpp port/host/overlay_online.cpp)
                target_link_libraries(imoq_host PRIVATE imgui)
            endif()
        else()
            message(STATUS "slangc not found: the web build draws software frames only (no WebGPU renderer)")
        endif()
        foreach(f index.html boot.js audio_worklet.js zip.js)
            configure_file("${CMAKE_CURRENT_SOURCE_DIR}/port/web/${f}" "${CMAKE_CURRENT_BINARY_DIR}/${f}" COPYONLY)
        endforeach()
    else()
        # Stage 1: under Node; NODERAWFS reads base.zip and the memory card from the real disk.
        target_link_options(imoq PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME
            "SHELL:--pre-js ${CMAKE_CURRENT_SOURCE_DIR}/port/web/node_env.js")
        set_property(TARGET imoq APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/web/node_env.js")
    endif()
    set_target_properties(imoq PROPERTIES SUFFIX ".js")
endif()

if(TARGET imgui AND TARGET imoq_lua AND TARGET imoq_miniz)
    target_sources(imoq_host PRIVATE
        port/host/ui_mods.cpp
        port/host/ui_mods_imgui.cpp
        port/host/ui_mods_game.cpp
        port/host/ui_mods_settings.cpp
        port/host/ui_mods_input.cpp
        port/host/ui_mods_menu.cpp
        port/host/ui_mods_chat.cpp
        port/host/ui_mods_hotkeys.cpp)
    target_link_libraries(imoq_host PRIVATE imoq_lua imoq_miniz)
    target_compile_definitions(imoq_host PUBLIC IMOQ_UI_MODS=1)
endif()

# Keep MinGW debug symbols alongside the executable for tools/symbolize_log.py.
if(MINGW AND CMAKE_OBJCOPY)
    add_custom_command(TARGET imoq POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}" --only-keep-debug "$<TARGET_FILE:imoq>" "$<TARGET_FILE_DIR:imoq>/imoq.debug"
        COMMAND "${CMAKE_OBJCOPY}" --strip-debug "--add-gnu-debuglink=$<TARGET_FILE_DIR:imoq>/imoq.debug" "$<TARGET_FILE:imoq>"
        VERBATIM)
endif()

if(WIN32)
    # The Aura mark (tools/make_aura_icon.py). Icon 1 is also the window's (host_sdl.cpp:
    # SDL_HINT_WINDOWS_INTRESOURCE_ICON); elsewhere the window's is port/host/aura_icon.inc.
    set(icon "${CMAKE_CURRENT_SOURCE_DIR}/port/host/aura.ico")
    set(manifest "${CMAKE_CURRENT_SOURCE_DIR}/port/imoq.manifest")
    if(IMOQ_MSVC_CLANG)
        target_sources(imoq PRIVATE "${manifest}")
        set(manifest_resource "")
    else()
        set(manifest_resource "1 24 \"${manifest}\"")
    endif()
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/imoq_icon.rc" "1 ICON \"${icon}\"\n${manifest_resource}\n#include \"${CMAKE_CURRENT_SOURCE_DIR}/port/version.rc\"\n")
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/imoq_icon.rc" PROPERTIES OBJECT_DEPENDS "${icon};${manifest};${CMAKE_CURRENT_SOURCE_DIR}/port/version.rc")
    target_sources(imoq PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/imoq_icon.rc")
endif()

if(IMOQ_BUILD_GAME)
    # Some units include other source files.
    file(STRINGS "${IMOQ_GAME}/units.txt" IMOQ_UNITS)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${IMOQ_GAME}/units.txt")
    set(IMOQ_GAME_SOURCES)
    foreach(unit IN LISTS IMOQ_UNITS)
        list(APPEND IMOQ_GAME_SOURCES "${IMOQ_GAME}/src/${unit}")
        if(unit MATCHES "\\.[cC][pP][pP]$" AND NOT unit STREQUAL "system/libcc3d.cpp") # sndSYS.CPP too
            set_property(SOURCE "${IMOQ_GAME}/src/${unit}" APPEND PROPERTY COMPILE_OPTIONS
                -include "${IMOQ_GAME}/include/prefix.pch")
        endif()
    endforeach()
    file(GLOB IMOQ_GAME_GLUE CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/game/*.cpp")
    list(APPEND IMOQ_GAME_SOURCES ${IMOQ_GAME_GLUE})
    set_property(SOURCE ${IMOQ_GAME_GLUE} APPEND PROPERTY COMPILE_OPTIONS -include "${IMOQ_GAME}/include/prefix.pch")

    add_library(imoq_game OBJECT ${IMOQ_GAME_SOURCES})
    target_compile_features(imoq_game PRIVATE cxx_std_20)
    target_link_libraries(imoq_game PRIVATE imoq_miniz)
    if(IMOQ_SANITIZE OR (IMOQ_CENSUS AND IMOQ_CENSUS_VPTR))
        set(IMOQ_GAME_RTTI -frtti)
    else()
        set(IMOQ_GAME_RTTI -fno-rtti)
    endif()
    target_compile_options(imoq_game PRIVATE
        ${IMOQ_QUOTE_INCLUDES}
        "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/port/include/pc_prelude.h\""
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions ${IMOQ_GAME_RTTI}>
        -fno-strict-aliasing $<$<BOOL:${IMOQ_CENSUS_WRAP}>:-fwrapv>
        ${IMOQ_CENSUS_FLAGS})
    # Headless builds have no pad: the game's "no controller" pause is left out (mother.cpp).
    if(IMOQ_HOST STREQUAL "headless")
        target_compile_definitions(imoq_game PRIVATE IMOQ_HEADLESS)
    endif()
    # The game's main() becomes the EE main thread's entry point.
    set_source_files_properties("${IMOQ_GAME}/src/system/main.cpp" PROPERTIES COMPILE_DEFINITIONS "main=ps2_game_main")
    target_sources(imoq PRIVATE $<TARGET_OBJECTS:imoq_game>)
    target_compile_definitions(imoq PRIVATE IMOQ_BUILD_GAME)
else()
    target_sources(imoq PRIVATE port/selftest.cpp port/game/net_valid.cpp)
    target_compile_options(imoq PRIVATE ${IMOQ_QUOTE_INCLUDES})
endif()

set(package_files "$<TARGET_FILE_NAME:imoq>\n")
foreach(component imoq_mpeg parallel_gs)
    if(TARGET ${component})
        add_dependencies(imoq ${component})
        string(APPEND package_files "$<TARGET_FILE_NAME:${component}>\n")
    endif()
endforeach()
if(IMOQ_BUILD_GAME AND IMOQ_HOST STREQUAL "sdl")
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/package-files.txt" CONTENT "${package_files}")
endif()

# ---- tests ----

enable_testing()
find_package(Python3 COMPONENTS Interpreter)
find_program(IMOQ_CARGO cargo HINTS "$ENV{HOME}/.cargo/bin")
if(Python3_Interpreter_FOUND AND IMOQ_CARGO)
    # the game's network code against the servers' (mmo/net, built by the test)
    add_test(NAME net_test COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/net_test/run.py" "$<TARGET_FILE:net_test>" 20)
    set_tests_properties(net_test PROPERTIES TIMEOUT 300)
endif()
if(Python3_Interpreter_FOUND)
    # lang/game.json and lang/ui.json list every translatable string (docs/translations.md)
    add_test(NAME lang_strings COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_lang.py" --check)
    # every description has the lines the menus read (a short one shows the next items' names)
    add_test(NAME item_text COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_item_text.py")
    # the tables languages and mods write into aren't const (writing there crashes on Linux)
    add_test(NAME text_tables COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_text_registry.py" --check)
endif()
if(NOT IMOQ_BUILD_GAME AND NOT IMOQ_WEB)
    add_executable(config_test tools/config_test.cpp)
    target_compile_options(config_test PRIVATE -UNDEBUG)
    target_link_libraries(config_test PRIVATE ps2rt)
    target_link_options(config_test PRIVATE ${IMOQ_LINK_FLAGS})
    add_test(NAME config_test COMMAND config_test)

    add_executable(glyph_test tools/glyph_test.cpp)
    target_compile_options(glyph_test PRIVATE -UNDEBUG)
    target_link_libraries(glyph_test PRIVATE ps2rt)
    target_link_options(glyph_test PRIVATE ${IMOQ_LINK_FLAGS})
    add_test(NAME glyph_test COMMAND glyph_test)

    if(TARGET imoq_miniz)
        add_executable(language_test tools/language_test.cpp)
        target_compile_options(language_test PRIVATE -UNDEBUG)
        target_link_libraries(language_test PRIVATE ps2rt)
        target_link_options(language_test PRIVATE "${IMOQ_LINK_FLAGS}")
        add_test(NAME language_test COMMAND language_test)
    endif()

    add_executable(memory_test tools/memory_test.cpp game/src/system/sysmem.cpp game/src/system/ringbuff.cpp)
    target_compile_options(memory_test PRIVATE ${IMOQ_QUOTE_INCLUDES} -DPC_PORT=1 -UNDEBUG)
    if(TARGET imoq_miniz)
        target_sources(memory_test PRIVATE game/src/system/ungzip.cpp)
        target_link_libraries(memory_test PRIVATE imoq_miniz)
    endif()
    target_link_options(memory_test PRIVATE ${IMOQ_LINK_FLAGS})
    add_test(NAME memory_test COMMAND memory_test)
endif()
if(NOT IMOQ_BUILD_GAME)
    add_test(NAME selftest COMMAND imoq --frames 600)
    set_tests_properties(selftest PROPERTIES ENVIRONMENT "IMOQ_SELFTEST_EXIT=30" TIMEOUT 30)
endif()
if(NOT IMOQ_WEB)
    add_test(NAME vif_unpack_test COMMAND imoq --gs-backend builtin)
    set_tests_properties(vif_unpack_test PROPERTIES ENVIRONMENT "IMOQ_VIF_SELFTEST=1;IMOQ_NO_LOG_FILE=1;SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy" TIMEOUT 30)
endif()

# Refresh optional includes after branch changes.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD")
    file(GLOB imoq_branch_candidates "${CMAKE_CURRENT_SOURCE_DIR}/port/host/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/game/*.cpp")
    foreach(f ${imoq_branch_candidates})
        file(READ "${f}" imoq_text)
        if(imoq_text MATCHES "__has_include|ui_mods_internal\\.h")
            set_source_files_properties("${f}" PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD")
        endif()
    endforeach()
endif()

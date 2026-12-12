cmake_minimum_required(VERSION 3.24)
project(IMOQ_Recomp LANGUAGES C CXX)

# ---- options ----

option(IMOQ_BUILD_GAME "Compile the game sources (game/)" OFF)
set(IMOQ_HOST "sdl" CACHE STRING "Platform backend: sdl, headless or web (the browser build, docs/web.md)")
set_property(CACHE IMOQ_HOST PROPERTY STRINGS sdl headless web)
option(IMOQ_FETCH_SDL "Download SDL3 if find_package(SDL3) fails" ON)

# The game's source: the branch's own tree (docs/modernization.md, milestone 5), first generated
# from IMOQ_Decomp and its PC patches; the decomp (the submodule) stays as the reference.
set(IMOQ_GAME "${CMAKE_CURRENT_SOURCE_DIR}/game")

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "IMOQ_Recomp needs clang (Linux), native Windows clang (MSVC ABI), or llvm-mingw clang (Windows): "
        "the decomp's headers use GNU extensions and unsigned __int128.")
endif()
# The web build (docs/web.md): Emscripten, wasm32. Its pointers are 32-bit, as the PS2's were.
set(IMOQ_WEB OFF)
if(EMSCRIPTEN)
    set(IMOQ_WEB ON)
elseif(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "IMOQ_Recomp targets 64-bit hosts only")
endif()

# Native Windows Clang targeting the MSVC ABI (clang/clang++ from LLVM or Visual Studio), as
# opposed to llvm-mingw (WIN32 AND MINGW).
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
# Targets: Windows and Linux on x86-64. Baseline: x86-64-v2 (SSE4.2, POPCNT), every x86-64 CPU
# since about 2009.
if(IMOQ_WEB)
    # wasm SIMD (Emscripten translates the SSE intrinsics), and threads (SharedArrayBuffer)
    add_compile_options(-msimd128 -msse4.2 -pthread)
    add_link_options(-pthread)
else()
    add_compile_options(-march=x86-64-v2)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Pointers handed to the emulated DMA controller must fit in 31 bits (see port/ps2/memory.h).
# Linux: a non-PIE executable keeps .data/.bss low; guest heaps and stacks come from MAP_32BIT.
# Windows: no ASLR, so allocations (thread stacks included) are made bottom-up from low
# addresses; EE threads check that their stacks are below 2 GiB.
set(CMAKE_POSITION_INDEPENDENT_CODE OFF)
set(IMOQ_LINK_FLAGS)
if(WIN32)
    # Fixed load address (no ASLR) so crash reports resolve directly against the exe and
    # EE RAM can be reserved below 256 MiB.
    if(IMOQ_MSVC_CLANG)
        list(APPEND IMOQ_LINK_FLAGS -Wl,/BASE:0x400000 -Wl,/DYNAMICBASE:NO -Wl,/HIGHENTROPYVA:NO)
    else()
        list(APPEND IMOQ_LINK_FLAGS -static -Wl,--image-base,0x400000 -Wl,--disable-dynamicbase -Wl,--disable-high-entropy-va)
    endif()
elseif(NOT IMOQ_WEB)
    # Not for position-independent targets (the GS backend's shared library).
    add_compile_options($<$<NOT:$<BOOL:$<TARGET_PROPERTY:POSITION_INDEPENDENT_CODE>>>:-fno-pie>)
    list(APPEND IMOQ_LINK_FLAGS -no-pie)
endif()

# Testing (Linux): build everything with these sanitizers, e.g. address,undefined. Left out of
# undefined: what the game does on purpose (unaligned access, as MWCC allows) and what needs RTTI
# the game isn't built with (vptr, function).
set(IMOQ_SANITIZE "" CACHE STRING "Linux: build with these sanitizers (address,undefined) for testing")
# A census of the game's undefined behaviour (docs/modernization.md, milestone 1): the undefined
# sanitizer with its vptr check (the game with RTTI, so a call through a pointer to an object of
# another class is caught: the PC layout's vtable-first offset), and without -fwrapv, so signed
# overflows are seen. Reports go on (UBSAN_OPTIONS=halt_on_error=0 by default).
option(IMOQ_CENSUS "Linux: a census build of the game's undefined behaviour (UBSan with vptr, no -fwrapv)" OFF)
option(IMOQ_CENSUS_WRAP "Build the game with -fwrapv (wrapping signed arithmetic), as before milestone 1" OFF)
option(IMOQ_CENSUS_VPTR "With IMOQ_CENSUS: the vptr check (needs RTTI in the game)" ON)
if(IMOQ_CENSUS AND NOT WIN32)
    # The game's code only (imoq_game, below): the census is of the game, and the runtime's threads
    # instrumented stalled the deterministic pacing.
    set(IMOQ_CENSUS_FLAGS -fsanitize=undefined -fno-sanitize=alignment,function -fno-omit-frame-pointer $<$<NOT:$<BOOL:${IMOQ_CENSUS_VPTR}>>:-fno-sanitize=vptr>)
    add_link_options(-fsanitize=undefined)
endif()
if(IMOQ_SANITIZE AND NOT WIN32)
    add_compile_options(-fsanitize=${IMOQ_SANITIZE} -fno-sanitize=alignment,vptr,function -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${IMOQ_SANITIZE})
endif()

# Header search order for code that includes the game's headers with quotes:
# port/include shims first (host libc forwarding), then the game's own headers (game/include).
# (SHELL: keeps CMake from de-duplicating the repeated -iquote flag.)
#
# Sony's SDK headers (in game/include, from the decomp) include each other with angle brackets
# (<eekernel.h>). That include folder can't go on the angle path itself: its libc headers
# (stdio.h, string.h, ...) would stand in for the host's everywhere. So each of its other headers
# gets a forwarding header in the build tree (to port/include's shim of that name if there is
# one), and only that folder is on the angle path.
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

# miniz (MIT; deflate, inflate; git submodule in third_party/miniz): the asset
# converter's PNGs and gzip, and the base and mods' zip archives (docs/modernization.md, milestone
# 7). The game build requires it; the self test builds without it.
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
    # (the game runs from base.zip, which it builds and reads with miniz, and its asset tools need it)
    message(FATAL_ERROR "The game build needs miniz in third_party/miniz: run `git submodule update --init third_party/miniz`")
else()
    message(STATUS "No third_party/miniz (git submodule update --init): the asset tools are left out")
endif()

file(GLOB IMOQ_PS2_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/*.cpp")
list(APPEND IMOQ_PS2_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/settings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/desktop_options.cpp" # (the desktop's own pages: their rows)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/config_file.cpp" # (imoq.ini, edited in place)
    "${CMAKE_CURRENT_SOURCE_DIR}/port/render/scene_capture.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/render/interp.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/render/mesh_decode.cpp")
add_library(ps2rt STATIC ${IMOQ_PS2_SOURCES})
target_include_directories(ps2rt PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/port")
target_compile_options(ps2rt PRIVATE ${IMOQ_QUOTE_INCLUDES} -Wall -Wextra -Wno-unused-parameter)
# The GS/VU models run per pixel and per instruction; optimize them fully.
target_compile_options(ps2rt PRIVATE -O3)
find_package(Threads REQUIRED)
target_link_libraries(ps2rt PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(ps2rt PUBLIC ws2_32) # the test hook's PINE server (ps2/pine_server.cpp)
endif()
if(TARGET imoq_miniz)
    target_link_libraries(ps2rt PUBLIC imoq_miniz)
    # The asset tree (milestone 7): the decomp's tools/assets ported (port/assets/).
    file(GLOB IMOQ_ASSETS_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/assets/*.cpp")
    target_sources(ps2rt PRIVATE ${IMOQ_ASSETS_SOURCES})
    target_compile_definitions(ps2rt PUBLIC IMOQ_HAVE_ASSETS=1)
endif()

target_link_libraries(ps2rt PUBLIC ${CMAKE_DL_LIBS}) # the GS backend library is loaded at run time

# Texture packs from a dump and an upscaler (tools/make_texture_pack.sh).
if(TARGET imoq_miniz)
    add_executable(imoq_texpack "${CMAKE_CURRENT_SOURCE_DIR}/tools/texpack/texpack.cpp")
    target_link_libraries(imoq_texpack PRIVATE imoq_miniz Threads::Threads)
    target_compile_options(imoq_texpack PRIVATE -Wall -Wextra)
    target_link_options(imoq_texpack PRIVATE ${IMOQ_LINK_FLAGS})
endif()

# Movie decoder library: FFmpeg's MPEG-2 decoder (LGPL) behind the C API of port/mpeg/mpg_api.h,
# built as imoq_mpeg.dll / libimoq_mpeg.so next to the executable and loaded at run time by
# port/ps2/libmpeg.cpp. Needs FFmpeg built by tools/build_ffmpeg.sh; without it movies are skipped.
if(WIN32)
    set(IMOQ_FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg-build/windows")
else()
    set(IMOQ_FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg-build/linux")
endif()
if(EXISTS "${IMOQ_FFMPEG_DIR}/lib/libavcodec.a")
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
        if(NOT IMOQ_MSVC_CLANG)
            target_link_options(imoq_mpeg PRIVATE -static)
        endif()
    else()
        target_link_libraries(imoq_mpeg PRIVATE m Threads::Threads)
        target_link_options(imoq_mpeg PRIVATE -Wl,--exclude-libs,ALL -Wl,-Bsymbolic)
    endif()
    target_compile_options(imoq_mpeg PRIVATE -O2)
else()
    message(STATUS "No FFmpeg build in ${IMOQ_FFMPEG_DIR} (tools/build_ffmpeg.sh): movies will be skipped")
endif()

# GS backend library: paraLLEl-GS (Vulkan compute; LGPLv3+) behind the C API of
# port/gs_parallel/pgs_api.h, built as parallel_gs.dll / libparallel_gs.so next to the
# executable and loaded at run time (port/ps2/gs_parallel.cpp), so it stays replaceable.
# Needs third_party/parallel-gs (docs/building.md); without it the built-in renderer draws.
set(IMOQ_PARALLEL_GS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/parallel-gs")
if(EXISTS "${IMOQ_PARALLEL_GS_DIR}/gs/gs_interface.hpp")
    option(IMOQ_PARALLEL_GS "Build the paraLLEl-GS backend library" ON)
else()
    set(IMOQ_PARALLEL_GS OFF)
endif()
if(IMOQ_PARALLEL_GS)
    set(PARALLEL_GS_STANDALONE ON CACHE BOOL "" FORCE)
    add_subdirectory("${IMOQ_PARALLEL_GS_DIR}" parallel-gs EXCLUDE_FROM_ALL)
    # Everything it builds goes into a shared library: position-independent (Linux).
    function(imoq_pic_targets dir)
        get_property(targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
        foreach(t IN LISTS targets)
            get_target_property(type ${t} TYPE)
            if(type MATCHES "STATIC_LIBRARY|OBJECT_LIBRARY")
                set_target_properties(${t} PROPERTIES POSITION_INDEPENDENT_CODE ON)
            endif()
        endforeach()
        get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
        foreach(d IN LISTS subdirs)
            imoq_pic_targets("${d}")
        endforeach()
    endfunction()
    imoq_pic_targets("${IMOQ_PARALLEL_GS_DIR}")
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
    "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/perf.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/profile.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/x86_emit.cpp")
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
                URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.20/SDL3-3.4.20.tar.gz
                DOWNLOAD_EXTRACT_TIMESTAMP ON)
            FetchContent_MakeAvailable(SDL3)
            set(IMOQ_SDL_BUILT_STATIC ON)
        endif()
    endif()
    # SDL builds the audio backends whose development files it finds (Linux: PulseAudio, which
    # WSLg's sound uses, PipeWire, ALSA); with none it has only its dummy and disk drivers,
    # and the game plays to nowhere.
    if(IMOQ_SDL_BUILT_STATIC AND NOT WIN32)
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

# Lua (MIT; the third_party/lua submodule): UI mods (docs/ui-mods.md).
# Without it mods' ui/ scripts are left out.
set(IMOQ_LUA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua")
if(EXISTS "${IMOQ_LUA_DIR}/lua.h")
    file(GLOB IMOQ_LUA_SOURCES "${IMOQ_LUA_DIR}/*.c")
    list(FILTER IMOQ_LUA_SOURCES EXCLUDE REGEX "/(lua|luac|onelua|ltests)\\.c$")
    add_library(imoq_lua STATIC ${IMOQ_LUA_SOURCES})
    target_include_directories(imoq_lua SYSTEM PUBLIC "${IMOQ_LUA_DIR}")
    target_compile_options(imoq_lua PRIVATE -O2 -w)
    target_compile_definitions(imoq_lua PUBLIC IMOQ_HAVE_LUA=1)
else()
    message(STATUS "No third_party/lua (git submodule update --init third_party/lua): UI mods are left out")
endif()

add_library(imoq_host STATIC "${CMAKE_CURRENT_SOURCE_DIR}/port/host/host_${IMOQ_HOST}.cpp")
target_link_libraries(imoq_host PUBLIC ps2rt)

# The renderers' Slang shaders (port/vk/shaders), file:entry:stage: SPIR-V for the Vulkan renderer,
# WGSL for the web build's WebGPU one.
set(IMOQ_SLANG_SPECS
    "present:vs_main:vertex"
    "present:fs_main:fragment"
    "ambient:vs_main:vertex"
    "ambient:fs_downsample:fragment"
    "ambient:fs_blur:fragment"
    "ambient:fs_temporal:fragment"
    "mesh:vs_static:vertex"
    "mesh:vs_skinned:vertex"
    "mesh:fs_main:fragment"
    "ui:vs_main:vertex"
    "ui:fs_main:fragment"
    "shadow:vs_volume:vertex"
    "shadow:fs_volume:fragment"
    "shadow:vs_composite:vertex"
    "shadow:fs_composite:fragment"
    "dof:vs_main:vertex"
    "dof:fs_coc_down:fragment"
    "dof:fs_bokeh:fragment"
    "dof:fs_composite:fragment"
    "post_fx:vs_main:vertex"
    "post_fx:fs_reflex:fragment"
    "post_fx:fs_noise:fragment"
    "post_fx:fs_invert:fragment")

# Locate Vulkan / Volk / VMA headers and build Native Vulkan renderer (for both sdl and headless hosts).
if(IMOQ_VULKAN)
    set(IMOQ_VK_INC_DIRS)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/Vulkan-Headers/include/vulkan/vulkan.h"
        AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/volk/volk.h"
        AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/VulkanMemoryAllocator/include/vk_mem_alloc.h")
        list(APPEND IMOQ_VK_INC_DIRS
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/Vulkan-Headers/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/volk"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/VulkanMemoryAllocator/include")
        message(STATUS "Native Vulkan headers: third_party submodules (slangc: ${IMOQ_SLANGC})")
    elseif(DEFINED ENV{VULKAN_SDK} AND EXISTS "$ENV{VULKAN_SDK}/Include/vulkan/vulkan.h")
        list(APPEND IMOQ_VK_INC_DIRS
            "$ENV{VULKAN_SDK}/Include"
            "$ENV{VULKAN_SDK}/Include/Volk"
            "$ENV{VULKAN_SDK}/Include/vma")
        message(STATUS "Native Vulkan headers: $ENV{VULKAN_SDK}/Include (slangc: ${IMOQ_SLANGC})")
    elseif(DEFINED ENV{VULKAN_SDK} AND EXISTS "$ENV{VULKAN_SDK}/include/vulkan/vulkan.h")
        list(APPEND IMOQ_VK_INC_DIRS
            "$ENV{VULKAN_SDK}/include"
            "$ENV{VULKAN_SDK}/include/Volk"
            "$ENV{VULKAN_SDK}/include/vma")
    else()
        include(FetchContent)
        FetchContent_Declare(vulkan_headers URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
        FetchContent_Declare(volk URL https://github.com/zeux/volk/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
        FetchContent_Declare(vma URL https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator/archive/refs/tags/v3.5.0.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON)
        FetchContent_MakeAvailable(vulkan_headers volk vma)
        list(APPEND IMOQ_VK_INC_DIRS "${vulkan_headers_SOURCE_DIR}/include" "${volk_SOURCE_DIR}" "${vma_SOURCE_DIR}/include")
    endif()

    # Compile all Slang shaders -> SPIR-V 1.4 -> embedded C++ headers
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(IMOQ_VK_SHADER_OUT "${CMAKE_CURRENT_BINARY_DIR}/generated/vk_shaders")
    file(MAKE_DIRECTORY "${IMOQ_VK_SHADER_OUT}")
    set(IMOQ_VK_SHADER_HEADERS)
    foreach(spec IN LISTS IMOQ_SLANG_SPECS)
        string(REPLACE ":" ";" parts "${spec}")
        list(GET parts 0 sfile)
        list(GET parts 1 sentry)
        list(GET parts 2 sstage)
        set(src "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/shaders/${sfile}.slang")
        set(spv "${IMOQ_VK_SHADER_OUT}/vk_${sfile}_${sentry}.spv")
        set(hdr "${IMOQ_VK_SHADER_OUT}/vk_${sfile}_${sentry}.h")
        add_custom_command(OUTPUT "${hdr}"
            COMMAND "${IMOQ_SLANGC}" "${src}" -target spirv -profile spirv_1_4 -matrix-layout-column-major -emit-spirv-directly -entry "${sentry}" -stage "${sstage}" -o "${spv}"
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_spirv.py" "${spv}" "${hdr}" "kVk_${sfile}_${sentry}"
            DEPENDS "${src}" "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/shaders/bindings.slang" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_spirv.py"
            COMMENT "Compiling Slang shader ${sfile}.slang (${sentry})")
        list(APPEND IMOQ_VK_SHADER_HEADERS "${hdr}")
    endforeach()
    add_custom_target(imoq_vk_shaders DEPENDS ${IMOQ_VK_SHADER_HEADERS})

    add_library(imoq_vk STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_deps.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_context.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_swapchain.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_staging.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_assets.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_renderer.cpp")
    add_dependencies(imoq_vk imoq_vk_shaders)
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/port/vk/vk_deps.cpp" PROPERTIES COMPILE_OPTIONS "-w")
    target_include_directories(imoq_vk PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/port" "${IMOQ_VK_SHADER_OUT}")
    target_include_directories(imoq_vk SYSTEM PUBLIC ${IMOQ_VK_INC_DIRS})
    target_compile_definitions(imoq_vk PUBLIC IMOQ_VULKAN=1 VK_NO_PROTOTYPES)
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
    set(IMOQ_IMGUI_SUBMODULE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
    if(EXISTS "${IMOQ_IMGUI_SUBMODULE}/imgui.cpp")
        set(imgui_SOURCE_DIR "${IMOQ_IMGUI_SUBMODULE}")
    else()
        include(FetchContent)
        FetchContent_Declare(imgui
            URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.0.tar.gz
            DOWNLOAD_EXTRACT_TIMESTAMP ON)
        FetchContent_MakeAvailable(imgui)
    endif()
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
    target_sources(imoq_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/host/debug_overlay.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/input.cpp")
    target_link_libraries(imoq_host PRIVATE imgui)
    if(WIN32)
        target_link_libraries(imoq_host PRIVATE psapi)
    endif()
    if(TARGET imoq_lua AND TARGET imoq_miniz)
        # UI mods (docs/ui-mods.md): Lua scripts in mods drawing with the overlay's ImGui.
        target_sources(imoq_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_imgui.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_game.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_settings.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_input.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_menu.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_chat.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_hotkeys.cpp")
        target_link_libraries(imoq_host PRIVATE imoq_lua imoq_miniz)
        target_compile_definitions(imoq_host PUBLIC IMOQ_UI_MODS=1)
    endif()
elseif(NOT IMOQ_HOST STREQUAL "headless" AND NOT IMOQ_HOST STREQUAL "web")
    message(FATAL_ERROR "IMOQ_HOST must be sdl, headless or web")
endif()

# ---- game ----

add_executable(imoq "${CMAKE_CURRENT_SOURCE_DIR}/port/main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/crash.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/profile.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/port/writable_rodata.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/games.cpp")
target_link_libraries(imoq PRIVATE imoq_host ps2rt)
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
    list(APPEND IMOQ_WEB_EH_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/port/ps2/cdvd.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/main.cpp")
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
            find_package(Python3 REQUIRED COMPONENTS Interpreter)
            set(IMOQ_WGSL_OUT "${CMAKE_CURRENT_BINARY_DIR}/generated/wgsl")
            file(MAKE_DIRECTORY "${IMOQ_WGSL_OUT}")
            set(IMOQ_WGSL_HEADERS)
            # (the vertex layouts' input locations, checked: tools/embed_wgsl.py)
            set(IMOQ_WGSL_INPUTS_ui_vs_main "pos=0,uvBounds=1,uv=2,color=3")
            set(IMOQ_WGSL_INPUTS_mesh_vs_static "pos=0,normal=1,color=2,uv=3")
            set(IMOQ_WGSL_INPUTS_shadow_vs_volume "pos=0,extrude=1")
            foreach(spec IN LISTS IMOQ_SLANG_SPECS)
                string(REPLACE ":" ";" parts "${spec}")
                list(GET parts 0 sfile)
                list(GET parts 1 sentry)
                list(GET parts 2 sstage)
                set(src "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/shaders/${sfile}.slang")
                set(wgsl "${IMOQ_WGSL_OUT}/wg_${sfile}_${sentry}.wgsl")
                set(hdr "${IMOQ_WGSL_OUT}/wg_${sfile}_${sentry}.h")
                set(check)
                if(DEFINED IMOQ_WGSL_INPUTS_${sfile}_${sentry})
                    set(check --inputs "${IMOQ_WGSL_INPUTS_${sfile}_${sentry}}")
                endif()
                add_custom_command(OUTPUT "${hdr}"
                    COMMAND "${IMOQ_SLANGC}" "${src}" -DIMOQ_WGSL -target wgsl -matrix-layout-column-major -entry "${sentry}" -stage "${sstage}" -o "${wgsl}"
                    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_wgsl.py" "${wgsl}" "${hdr}" "kWg_${sfile}_${sentry}" ${check}
                    DEPENDS "${src}" "${CMAKE_CURRENT_SOURCE_DIR}/port/vk/shaders/bindings.slang" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_wgsl.py"
                    COMMENT "Compiling Slang shader ${sfile}.slang (${sentry}) to WGSL")
                list(APPEND IMOQ_WGSL_HEADERS "${hdr}")
            endforeach()
            add_custom_target(imoq_wgsl_shaders DEPENDS ${IMOQ_WGSL_HEADERS})
            target_sources(imoq_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/web/wgpu_renderer.cpp")
            add_dependencies(imoq_host imoq_wgsl_shaders)
            target_include_directories(imoq_host PRIVATE "${IMOQ_WGSL_OUT}")
            target_compile_definitions(imoq_host PRIVATE IMOQ_WEBGPU=1)
            target_compile_options(imoq_host PRIVATE --use-port=emdawnwebgpu)
            target_link_options(imoq PRIVATE --use-port=emdawnwebgpu)
            # UI mods (docs/ui-mods.md) on the web: Dear ImGui drawn by the WebGPU renderer, in place
            # of the native overlay (port/web/web_overlay.cpp; port/web/sdl_shim for the SDL names
            # the shared code takes).
            set(imgui_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
            if(TARGET imoq_lua AND TARGET imoq_miniz AND EXISTS "${imgui_SOURCE_DIR}/imgui.cpp")
                add_library(imgui STATIC "${imgui_SOURCE_DIR}/imgui.cpp" "${imgui_SOURCE_DIR}/imgui_draw.cpp"
                    "${imgui_SOURCE_DIR}/imgui_tables.cpp" "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
                    "${imgui_SOURCE_DIR}/backends/imgui_impl_wgpu.cpp")
                target_include_directories(imgui PUBLIC "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
                target_compile_definitions(imgui PUBLIC IMGUI_IMPL_WEBGPU_BACKEND_DAWN)
                target_compile_options(imgui PRIVATE --use-port=emdawnwebgpu -O2)
                target_include_directories(imoq_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/web/sdl_shim")
                target_sources(imoq_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/web/web_overlay.cpp"
                    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_imgui.cpp"
                    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_game.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_settings.cpp"
                    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_input.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_menu.cpp"
                    "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_chat.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/host/ui_mods_hotkeys.cpp")
                target_link_libraries(imoq_host PRIVATE imgui imoq_lua imoq_miniz)
                target_compile_definitions(imoq_host PUBLIC IMOQ_UI_MODS=1)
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
if(TARGET imoq_mpeg)
    add_dependencies(imoq imoq_mpeg) # loaded at run time, built with the game
endif()
# Windows: the debug information to imoq.debug beside the executable, linked by name. Windows maps
# an image's debug sections with it (about 70 MB from 0x400000 up), taking the addresses below
# 256 MiB that EE RAM needs (port/ps2/memory.h). The image's addresses are unchanged, and the
# symbolizers find imoq.debug through the link (tools/symbolize_log.py --exe .../imoq.exe).
if(WIN32 AND NOT IMOQ_MSVC_CLANG AND CMAKE_OBJCOPY)
    add_custom_command(TARGET imoq POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}" --only-keep-debug "$<TARGET_FILE:imoq>" "$<TARGET_FILE_DIR:imoq>/imoq.debug"
        COMMAND "${CMAKE_OBJCOPY}" --strip-debug "--add-gnu-debuglink=$<TARGET_FILE_DIR:imoq>/imoq.debug" "$<TARGET_FILE:imoq>"
        VERBATIM)
endif()
if(TARGET parallel_gs)
    add_dependencies(imoq parallel_gs) # loaded at run time, built with the game
endif()

# The executable's icon (Windows): Kite's party portrait, made by tools/make_icon.py from your
# own disc image (the art is the game's, so it isn't kept in the repository). Without
# IMOQ_ICON_ISO the executable has no icon.
set(IMOQ_ICON_ISO "" CACHE FILEPATH "Vol. 4 disc image (Quarantine) to make the executable's icon from (tools/make_icon.py)")
if(WIN32 AND IMOQ_ICON_ISO)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(icon "${CMAKE_CURRENT_BINARY_DIR}/imoq.ico")
    add_custom_command(OUTPUT "${icon}"
        COMMAND Python3::Interpreter -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icon.py" "${IMOQ_ICON_ISO}" "${icon}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icon.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/ccs_extract.py"
        COMMENT "Making the executable's icon from ${IMOQ_ICON_ISO}")
    # Icon 1 is also the window's (host_sdl.cpp: SDL_HINT_WINDOWS_INTRESOURCE_ICON).
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/imoq_icon.rc" "1 ICON \"${icon}\"\n")
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/imoq_icon.rc" PROPERTIES OBJECT_DEPENDS "${icon}")
    target_sources(imoq PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/imoq_icon.rc")
endif()

if(IMOQ_BUILD_GAME)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    # The units compiled (others are included by them: sysmem.cpp by system.cpp).
    file(STRINGS "${IMOQ_GAME}/units.txt" IMOQ_UNITS)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${IMOQ_GAME}/units.txt")
    set(IMOQ_GAME_SOURCES)
    foreach(unit IN LISTS IMOQ_UNITS)
        list(APPEND IMOQ_GAME_SOURCES "${IMOQ_GAME}/src/${unit}")
        # As the decomp's configure.py: game C++ units see the engine headers of
        # include/prefix.pch (retail's precompiled header), except libcc3d.
        if(unit MATCHES "\\.[cC][pP][pP]$" AND NOT unit STREQUAL "system/libcc3d.cpp") # sndSYS.CPP too
            set_property(SOURCE "${IMOQ_GAME}/src/${unit}" APPEND PROPERTY COMPILE_OPTIONS
                -include "${IMOQ_GAME}/include/prefix.pch")
        endif()
    endforeach()
    # Absolute symbols: the VU microprogram entry points (the code uses their addresses as VU
    # micro memory offsets), which the decomp defines by assembling ccInitDL.dsm, kept in
    # port/game/vu_entry_points.txt.
    set(IMOQ_IMPORTS_SRC "${CMAKE_CURRENT_BINARY_DIR}/game_imports.cpp")
    set(IMOQ_IMPORTS_TEXT "// Generated by CMakeLists.txt from port/game/vu_entry_points.txt.\n__asm__(\n")
    set(IMOQ_IMPORTS_COUNT 0)
    foreach(imports "${CMAKE_CURRENT_SOURCE_DIR}/port/game/vu_entry_points.txt")
        if(EXISTS "${imports}")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${imports}")
            file(STRINGS "${imports}" import_lines REGEX "^[A-Za-z_][A-Za-z0-9_]* = 0x[0-9A-Fa-f]+;")
            foreach(line IN LISTS import_lines)
                string(REGEX REPLACE "^([A-Za-z_][A-Za-z0-9_]*) = (0x[0-9A-Fa-f]+);.*" "\\1;\\2" pair "${line}")
                list(GET pair 0 sym)
                list(GET pair 1 value)
                string(FIND "${IMOQ_IMPORTS_TEXT}" ".globl ${sym}\\n" seen)
                if(seen EQUAL -1)
                    string(APPEND IMOQ_IMPORTS_TEXT "    \".globl ${sym}\\n.set ${sym}, ${value}\\n\"\n")
                    if(IMOQ_MSVC_CLANG)
                        # Game C++ units declare VU entry points as `extern unsigned int <sym>[];`.
                        string(APPEND IMOQ_IMPORTS_TEXT "    \".globl \\\"?${sym}@@3PAIA\\\"\\n.set \\\"?${sym}@@3PAIA\\\", ${value}\\n\"\n")
                    endif()
                    math(EXPR IMOQ_IMPORTS_COUNT "${IMOQ_IMPORTS_COUNT} + 1")
                endif()
            endforeach()
        endif()
    endforeach()
    string(APPEND IMOQ_IMPORTS_TEXT ");\n")
    if(IMOQ_IMPORTS_COUNT EQUAL 0)
        set(IMOQ_IMPORTS_TEXT "// No absolute symbols.\n")
    endif()
    if(IMOQ_WEB)
        # wasm objects have no absolute symbols: constants instead (game/include/system/vucode.h)
        set(IMOQ_IMPORTS_TEXT "// No absolute symbols (the web build: vu_entry_points.h).\n")
        set(vu_header "// Generated by CMakeLists.txt from port/game/vu_entry_points.txt.\n#pragma once\n")
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/port/game/vu_entry_points.txt" import_lines REGEX "^[A-Za-z_][A-Za-z0-9_]* = 0x[0-9A-Fa-f]+;")
        foreach(line IN LISTS import_lines)
            string(REGEX REPLACE "^([A-Za-z_][A-Za-z0-9_]*) = (0x[0-9A-Fa-f]+);.*" "#define \\1 ((unsigned int*)\\2)" def "${line}")
            string(APPEND vu_header "${def}\n")
        endforeach()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/vu")
        file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/vu/vu_entry_points.h" CONTENT "${vu_header}" @ONLY)
    endif()
    file(CONFIGURE OUTPUT "${IMOQ_IMPORTS_SRC}" CONTENT "${IMOQ_IMPORTS_TEXT}" @ONLY)
    list(APPEND IMOQ_GAME_SOURCES "${IMOQ_IMPORTS_SRC}")
    if(IMOQ_MSVC_CLANG)
        # MSVC C++ ABI mangles return types and global variable types (unlike MWCC/Itanium ABI).
        # Map the handful of cross-TU type-mismatched game declarations to their definitions via
        # linker /ALTERNATENAME without altering retail layouts or decomp headers.
        set(_imoq_msvc_aliases
            "?RAD2DEG@@YAHM@Z=?RAD2DEG@@YAFM@Z"
            "?checkHitResultAttlibute@@YAHXZ=?checkHitResultAttlibute@@YAIXZ"
            "?g_leafDeadGen@@3PAVccParticleGeneratorParam@@A=?g_leafDeadGen@@3VccParticleGeneratorParam@@A"
            "?chatActionStr@@3PEADEA=?chatActionStr@@3PAPEADA"
            "?hdSynPortVol@@3PAIA=?hdSynPortVol@@3PAGA")
        foreach(_msg weaponMsg fairyMsg itemMsg magicMsg recordMsg breedMsg)
            list(APPEND _imoq_msvc_aliases "?${_msg}@@3PAVccEvMsgData@@A=?${_msg}@@3PAPEAVccEvMsgData@@A")
        endforeach()
        foreach(_idx RANGE 0 35)
            list(APPEND _imoq_msvc_aliases "?pcMsg${_idx}@@3PAVccEvMsgData@@A=?pcMsg${_idx}@@3PAPEAVccEvMsgData@@A")
        endforeach()
        foreach(_idx RANGE 0 7)
            list(APPEND _imoq_msvc_aliases "?tpcMsg${_idx}@@3PAVccEvMsgData@@A=?tpcMsg${_idx}@@3PAPEAVccEvMsgData@@A")
        endforeach()
        set(IMOQ_MSVC_ALIASES_RSP "${CMAKE_CURRENT_BINARY_DIR}/msvc_abi_aliases.rsp")
        set(_rsp_content "")
        foreach(_pair IN LISTS _imoq_msvc_aliases)
            string(APPEND _rsp_content "/ALTERNATENAME:${_pair}\n")
        endforeach()
        # Use file(WRITE) (not file(CONFIGURE ... @ONLY)) because MSVC mangled names contain '@...@'.
        set(_prev_rsp "")
        if(EXISTS "${IMOQ_MSVC_ALIASES_RSP}")
            file(READ "${IMOQ_MSVC_ALIASES_RSP}" _prev_rsp)
        endif()
        if(NOT _prev_rsp STREQUAL _rsp_content)
            file(WRITE "${IMOQ_MSVC_ALIASES_RSP}" "${_rsp_content}")
        endif()
        target_link_options(imoq PRIVATE "-Wl,@${IMOQ_MSVC_ALIASES_RSP}")
    endif()
    # Port-side game code, compiled like the game's own units (port/game/).
    file(GLOB IMOQ_GAME_GLUE CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/port/game/*.cpp")
    list(APPEND IMOQ_GAME_SOURCES ${IMOQ_GAME_GLUE})
    # ... against the same prefix, so they see the engine headers as the game units do.
    set_property(SOURCE ${IMOQ_GAME_GLUE} APPEND PROPERTY COMPILE_OPTIONS -include "${IMOQ_GAME}/include/prefix.pch")

    add_library(imoq_game OBJECT ${IMOQ_GAME_SOURCES})
    if(IMOQ_MSVC_CLANG)
        # MSVC's UCRT and STL headers use C++11/14 constructs (e.g. noexcept) unconditionally.
        set(IMOQ_GAME_CXX_STD -std=gnu++20 -Wno-c++11-narrowing -Wno-writable-strings -Wno-register)
    else()
        set(IMOQ_GAME_CXX_STD -std=gnu++20 -Wno-c++11-narrowing -Wno-register)
    endif()
    if(IMOQ_WEB)
        target_include_directories(imoq_game PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/vu")
    endif()
    target_compile_options(imoq_game PRIVATE
        ${IMOQ_QUOTE_INCLUDES}
        "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/port/include/pc_prelude.h\""
        $<$<COMPILE_LANGUAGE:CXX>:${IMOQ_GAME_CXX_STD} -fno-exceptions $<IF:$<AND:$<BOOL:${IMOQ_CENSUS}>,$<BOOL:${IMOQ_CENSUS_VPTR}>>,-frtti,-fno-rtti>>
        # Standard C++ semantics: the member calls through null pointers and the shifts the game
        # made are ported (docs/modernization.md, milestone 1), so neither -fwrapv nor
        # -fno-delete-null-pointer-checks; IMOQ_CENSUS (above) finds any that remain.
        -fno-strict-aliasing $<$<BOOL:${IMOQ_CENSUS_WRAP}>:-fwrapv>
        ${IMOQ_CENSUS_FLAGS}
        -w)
    # Headless builds have no pad: the game's "no controller" pause is left out (mother.cpp).
    if(IMOQ_HOST STREQUAL "headless")
        target_compile_definitions(imoq_game PRIVATE IMOQ_HEADLESS)
    endif()
    # The game's main() becomes the EE main thread's entry point.
    set_source_files_properties("${IMOQ_GAME}/src/system/main.cpp" PROPERTIES COMPILE_DEFINITIONS "main=ps2_game_main")
    # The linker defines its own _end (the end of the host image); the heap sizing in
    # ccHeap::InitFirst (sysmem.cpp, built inside system.cpp) reads the PS2 link's _end, provided as ps2_end.
    set_source_files_properties("${IMOQ_GAME}/src/system/system.cpp" PROPERTIES COMPILE_DEFINITIONS "_end=ps2_end")
    target_sources(imoq PRIVATE $<TARGET_OBJECTS:imoq_game>)
    target_compile_definitions(imoq PRIVATE IMOQ_BUILD_GAME)
    target_compile_definitions(ps2rt PRIVATE IMOQ_BUILD_GAME)
else()
    target_sources(imoq PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/port/selftest.cpp")
    target_compile_options(imoq PRIVATE ${IMOQ_QUOTE_INCLUDES})
endif()

# ---- tests ----

enable_testing()
if(NOT IMOQ_BUILD_GAME)
    add_test(NAME selftest COMMAND imoq --frames 600)
    set_tests_properties(selftest PROPERTIES ENVIRONMENT "IMOQ_SELFTEST_EXIT=30" TIMEOUT 30)
endif()

# Branch features: some files choose their parts with __has_include (a header only some branches
# have, such as ps2/hotbar.h or net/online.h). A header that isn't there leaves no dependency in the
# build, so in a build folder shared by branches (build/v-*) a branch switch would keep the other
# branch's choice (the online calls missing, say). Those files are built again whenever HEAD moves.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD")
    file(GLOB imoq_branch_candidates "${CMAKE_CURRENT_SOURCE_DIR}/port/host/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/port/game/*.cpp")
    foreach(f ${imoq_branch_candidates})
        file(READ "${f}" imoq_text)
        if(imoq_text MATCHES "__has_include|ui_mods_internal\\.h")
            set_source_files_properties("${f}" PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD")
        endif()
    endforeach()
endif()

# Native Windows x64 via Clang targeting the MSVC ABI (x86_64-pc-windows-msvc).
# Supports both standalone LLVM installs (e.g. F:\llvm, C:\Program Files\LLVM, or LLVM_ROOT)
# and Visual Studio's bundled Clang/LLVM (set IMOQ_CLANG_VARIANT=vs to prefer VS Clang).
# Uses the GNU-style clang/clang++ driver with lld-link and the static MSVC CRT.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

set(IMOQ_CLANG_VARIANT "auto" CACHE STRING "Native Windows Clang selection: auto (LLVM_ROOT/PATH/F:\\llvm/Program Files, then VS) or vs (Visual Studio bundled LLVM)")
set_property(CACHE IMOQ_CLANG_VARIANT PROPERTY STRINGS auto vs)

function(_imoq_find_vs_clang out_var)
    set(_result "")
    set(_vswhere "$ENV{ProgramFiles\(x86\)}/Microsoft Visual Studio/Installer/vswhere.exe")
    if(NOT EXISTS "${_vswhere}")
        set(_vswhere "C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe")
    endif()
    if(EXISTS "${_vswhere}")
        execute_process(
            COMMAND "${_vswhere}" -all -products * -sort -property installationPath
            OUTPUT_VARIABLE _vs_paths
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        string(REPLACE "\r\n" "\n" _vs_paths "${_vs_paths}")
        string(REPLACE "\n" ";" _vs_paths "${_vs_paths}")
        foreach(_vs IN LISTS _vs_paths)
            foreach(_sub "VC/Tools/Llvm/x64/bin" "VC/Tools/Llvm/bin")
                if(EXISTS "${_vs}/${_sub}/clang.exe" AND EXISTS "${_vs}/${_sub}/clang++.exe")
                    set(_result "${_vs}/${_sub}")
                    break()
                endif()
            endforeach()
            if(_result)
                break()
            endif()
        endforeach()
    endif()
    set(${out_var} "${_result}" PARENT_SCOPE)
endfunction()

function(_imoq_is_native_clang_bin dir out_var)
    set(_ok FALSE)
    if(EXISTS "${dir}/clang.exe" AND EXISTS "${dir}/clang++.exe")
        string(TOLOWER "${dir}" _lower)
        if(NOT _lower MATCHES "(msys|mingw)")
            set(_ok TRUE)
        endif()
    endif()
    set(${out_var} "${_ok}" PARENT_SCOPE)
endfunction()

set(_clang_bin "")

# 1. Explicit LLVM_ROOT cache variable or environment variable.
if(DEFINED LLVM_ROOT AND NOT "${LLVM_ROOT}" STREQUAL "")
    if(EXISTS "${LLVM_ROOT}/bin/clang.exe")
        set(_clang_bin "${LLVM_ROOT}/bin")
    elseif(EXISTS "${LLVM_ROOT}/clang.exe")
        set(_clang_bin "${LLVM_ROOT}")
    else()
        message(FATAL_ERROR "LLVM_ROOT='${LLVM_ROOT}' does not contain clang.exe")
    endif()
elseif(DEFINED ENV{LLVM_ROOT} AND NOT "$ENV{LLVM_ROOT}" STREQUAL "" AND NOT IMOQ_CLANG_VARIANT STREQUAL "vs")
    if(EXISTS "$ENV{LLVM_ROOT}/bin/clang.exe")
        set(_clang_bin "$ENV{LLVM_ROOT}/bin")
    elseif(EXISTS "$ENV{LLVM_ROOT}/clang.exe")
        set(_clang_bin "$ENV{LLVM_ROOT}")
    endif()
endif()

# 2. If VS variant requested, prefer Visual Studio's bundled LLVM/Clang.
if(NOT _clang_bin AND IMOQ_CLANG_VARIANT STREQUAL "vs")
    _imoq_find_vs_clang(_clang_bin)
endif()

# 3. Search PATH for a non-MinGW/MSYS clang.exe, then common standalone LLVM locations.
if(NOT _clang_bin)
    find_program(_path_clang NAMES clang.exe NO_CACHE)
    if(_path_clang)
        get_filename_component(_path_dir "${_path_clang}" DIRECTORY)
        _imoq_is_native_clang_bin("${_path_dir}" _is_native)
        if(_is_native)
            set(_clang_bin "${_path_dir}")
        endif()
    endif()
endif()

if(NOT _clang_bin)
    foreach(_candidate
        "F:/LLVM/bin"
        "F:/llvm/bin"
        "C:/Program Files/LLVM/bin"
        "$ENV{ProgramFiles}/LLVM/bin"
    )
        _imoq_is_native_clang_bin("${_candidate}" _is_native)
        if(_is_native)
            set(_clang_bin "${_candidate}")
            break()
        endif()
    endforeach()
endif()

# 4. Fallback to Visual Studio's bundled LLVM/Clang.
if(NOT _clang_bin)
    _imoq_find_vs_clang(_clang_bin)
endif()

if(NOT _clang_bin)
    message(FATAL_ERROR
        "Native Windows Clang not found. Install LLVM (e.g. F:\\llvm or C:\\Program Files\\LLVM), "
        "install the Visual Studio 'C++ Clang Compiler for Windows' component, or pass -DLLVM_ROOT=<path>.")
endif()

file(TO_CMAKE_PATH "${_clang_bin}" _clang_bin)
message(STATUS "Native Windows Clang toolchain: ${_clang_bin}")

set(CMAKE_C_COMPILER "${_clang_bin}/clang.exe")
set(CMAKE_CXX_COMPILER "${_clang_bin}/clang++.exe")
set(CMAKE_C_COMPILER_TARGET "x86_64-pc-windows-msvc")
set(CMAKE_CXX_COMPILER_TARGET "x86_64-pc-windows-msvc")

if(EXISTS "${_clang_bin}/llvm-ar.exe")
    set(CMAKE_AR "${_clang_bin}/llvm-ar.exe")
endif()
if(EXISTS "${_clang_bin}/llvm-ranlib.exe")
    set(CMAKE_RANLIB "${_clang_bin}/llvm-ranlib.exe")
endif()
if(EXISTS "${_clang_bin}/llvm-rc.exe")
    set(CMAKE_RC_COMPILER "${_clang_bin}/llvm-rc.exe")
endif()
if(EXISTS "${_clang_bin}/lld-link.exe")
    set(CMAKE_LINKER "${_clang_bin}/lld-link.exe")
    set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
    set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld")
    set(CMAKE_MODULE_LINKER_FLAGS_INIT "-fuse-ld=lld")
endif()

# Static MSVC CRT so imoq.exe runs standalone without VC++ redistributable DLLs.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)

# CMake's Windows-Clang module defaults CMAKE_BUILD_TYPE to Debug if unset; match Linux/MinGW.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Build type" FORCE)
endif()

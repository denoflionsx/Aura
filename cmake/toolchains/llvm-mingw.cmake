# Windows x64 via llvm-mingw (clang, MinGW-w64 headers, UCRT).
# Works for cross-compiling from Linux/WSL (tools/fetch_toolchain.sh) and natively
# on Windows with an llvm-mingw install on PATH or in LLVM_MINGW_ROOT.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT LLVM_MINGW_ROOT)
    if(DEFINED ENV{LLVM_MINGW_ROOT})
        set(LLVM_MINGW_ROOT "$ENV{LLVM_MINGW_ROOT}")
    elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../tools/toolchain/llvm-mingw")
        set(LLVM_MINGW_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../tools/toolchain/llvm-mingw")
    endif()
endif()

set(_triple x86_64-w64-mingw32)
if(LLVM_MINGW_ROOT)
    set(_bin "${LLVM_MINGW_ROOT}/bin/")
else()
    set(_bin "")
endif()
if(CMAKE_HOST_WIN32)
    set(_exe ".exe")
else()
    set(_exe "")
endif()

set(CMAKE_C_COMPILER "${_bin}${_triple}-clang${_exe}")
set(CMAKE_CXX_COMPILER "${_bin}${_triple}-clang++${_exe}")
set(CMAKE_RC_COMPILER "${_bin}${_triple}-windres${_exe}")
set(CMAKE_AR "${_bin}llvm-ar${_exe}")
set(CMAKE_RANLIB "${_bin}llvm-ranlib${_exe}")

if(LLVM_MINGW_ROOT)
    set(CMAKE_FIND_ROOT_PATH "${LLVM_MINGW_ROOT}/${_triple}")
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

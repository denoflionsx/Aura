# Linux arm64, cross-compiled with the host's clang and lld against third_party/sysroot-arm64
# (tools/fetch_arm64_sysroot.sh: Debian 12's glibc, libstdc++ and the headers SDL3 needs).
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(IMOQ_ARM64_SYSROOT "${CMAKE_CURRENT_LIST_DIR}/../../third_party/sysroot-arm64")
get_filename_component(IMOQ_ARM64_SYSROOT "${IMOQ_ARM64_SYSROOT}" ABSOLUTE)
if(NOT EXISTS "${IMOQ_ARM64_SYSROOT}/usr/include/stdio.h")
    message(FATAL_ERROR "No arm64 sysroot in ${IMOQ_ARM64_SYSROOT}: run tools/fetch_arm64_sysroot.sh")
endif()

set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_C_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_ASM_COMPILER_TARGET aarch64-linux-gnu)
set(CMAKE_SYSROOT "${IMOQ_ARM64_SYSROOT}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-fuse-ld=lld")

set(CMAKE_FIND_ROOT_PATH "${IMOQ_ARM64_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# pkg-config (SDL3's backend checks) reads the sysroot's .pc files, paths under it.
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${IMOQ_ARM64_SYSROOT}")
set(ENV{PKG_CONFIG_LIBDIR} "${IMOQ_ARM64_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:${IMOQ_ARM64_SYSROOT}/usr/share/pkgconfig:${IMOQ_ARM64_SYSROOT}/usr/lib/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")

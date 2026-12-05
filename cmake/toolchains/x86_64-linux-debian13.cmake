# Linux x64 release builds (CMakePresets.json: linux-release, linux-release-headless): the host's
# clang and lld against third_party/sysroot-linux (tools/fetch_linux_sysroot.sh: Debian 13's
# glibc 2.41 and libstdc++ 14, and the headers SDL3 needs), so what's built runs on any x64
# distribution at least that new, not only on ones as new as the build machine. The same
# architecture as the host, so tools built here and run during the build still run.
set(IMOQ_LINUX_SYSROOT "${CMAKE_CURRENT_LIST_DIR}/../../third_party/sysroot-linux")
get_filename_component(IMOQ_LINUX_SYSROOT "${IMOQ_LINUX_SYSROOT}" ABSOLUTE)
if(NOT EXISTS "${IMOQ_LINUX_SYSROOT}/usr/include/stdio.h")
    message(FATAL_ERROR "No Linux sysroot in ${IMOQ_LINUX_SYSROOT}: run tools/fetch_linux_sysroot.sh")
endif()

set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_C_COMPILER_TARGET x86_64-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET x86_64-linux-gnu)
set(CMAKE_ASM_COMPILER_TARGET x86_64-linux-gnu)
set(CMAKE_SYSROOT "${IMOQ_LINUX_SYSROOT}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-fuse-ld=lld")

set(CMAKE_FIND_ROOT_PATH "${IMOQ_LINUX_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# pkg-config (SDL3's backend checks) reads the sysroot's .pc files, paths under it.
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${IMOQ_LINUX_SYSROOT}")
set(ENV{PKG_CONFIG_LIBDIR} "${IMOQ_LINUX_SYSROOT}/usr/lib/x86_64-linux-gnu/pkgconfig:${IMOQ_LINUX_SYSROOT}/usr/share/pkgconfig:${IMOQ_LINUX_SYSROOT}/usr/lib/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")
